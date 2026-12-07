#include "ui/form_window_view.h"
#include "designer/uid/uid_navigation.h"
#include "designer/uid/uid_selection.h"
#include "ui/dialog.h"
#include "ui/file_dialog.h"
#include "designer/uid/uid_display_fields.h"
#include "designer/uid/uid_button.h"
#include "designer/uid/uid_common.h"
#include "designer/uid/uid_panel.h"
#include "platform/path.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { BROWSE, CLEAR, CANCEL, APPLY, BUTTONS };
static const int edgeBits[]={XUI_WINDOW_EDGE_LEFT,XUI_WINDOW_EDGE_TOP,XUI_WINDOW_EDGE_RIGHT,XUI_WINDOW_EDGE_BOTTOM};
static const char* const imageAlignKeys[]={"behavior.alignX","behavior.alignY"};

struct xide_form_window_view {
    xide_app* app;
    uid_document* model;
    uid_id node;
    uint64_t modelId, revision;
    int kind, syncing,indicatorKind;
    char* directory;
    xui_widget window, status, source, image, diagram, separatorText, fields[8], tint, mode, buttons[BUTTONS];
    xui_widget align[2];
    xui_widget atlas, state;
    uid_button_patches patches;
    char *initialPatches;
    struct { uint32_t fill,border; float width; } buttonVisuals[UID_BUTTON_STATES];
    uint32_t normalText, disabledText;
    int activeState, cropping, cropX, cropY, qrPreviewMax;
    xui_surface preview;
    xui_file_dialog picker;
};

static int indicatorForm(int kind)
{
    return kind==XIDE_FORM_INDICATOR || kind==XIDE_FORM_TOGGLE_INDICATOR || kind==XIDE_FORM_CHECKBOX_INDICATOR;
}

static int joystickArtwork(int kind)
{
    return kind>=XIDE_FORM_JOYSTICK_BASE && kind<=XIDE_FORM_JOYSTICK_RIPPLE;
}

static int buttonArtwork(int kind)
{
    return kind>=XIDE_FORM_BUTTON_ICON && kind<=XIDE_FORM_BUTTON_PATCHES;
}

static int patchKind(const xide_form_window_view* view)
{
    if (joystickArtwork(view->kind)) return UID_ARTWORK_JOYSTICK_BASE+view->kind-XIDE_FORM_JOYSTICK_BASE;
    if (view->kind==XIDE_FORM_BUTTON_BADGE) return UID_ARTWORK_BUTTON_BADGE;
    if (view->kind==XIDE_FORM_PANEL_ICON) return UID_ARTWORK_PANEL_ICON;
    return view->kind==XIDE_FORM_PROGRESS_TRACK ? UID_ARTWORK_TRACK :
           view->kind==XIDE_FORM_PROGRESS_FILL ? UID_ARTWORK_FILL :
           view->kind==XIDE_FORM_IMAGE ? UID_ARTWORK_IMAGE :
           view->kind==XIDE_FORM_BREADCRUMB_ICON ? UID_ARTWORK_BREADCRUMB :
           indicatorForm(view->kind) ? UID_ARTWORK_INDICATOR : UID_ARTWORK_ICON;
}

static int isPatch(const xide_form_window_view* view)
{
    int kind=patchKind(view);
    return kind==UID_ARTWORK_TRACK || kind==UID_ARTWORK_FILL || view->kind==XIDE_FORM_BUTTON_PATCHES;
}

static int geometryCount(const xide_form_window_view* view)
{
    if (view->kind==XIDE_FORM_QR_ICON || view->kind==XIDE_FORM_BREADCRUMB_ICON) return 5;
    return isPatch(view) || view->kind==XIDE_FORM_IMAGE || indicatorForm(view->kind) ? 8 : 4;
}

static const char* geometryKey(const xide_form_window_view* view, int index)
{
    const uid_artwork_fields* fields=uidArtworkFields(patchKind(view));
    if (index<4) return fields->crop[index];
    if (view->kind==XIDE_FORM_BREADCRUMB_ICON) return "metrics.separatorIconSize";
    return view->kind==XIDE_FORM_QR_ICON ? "metrics.iconSize" : fields->slice[index-4];
}

static void status(xide_form_window_view* view, const char* text)
{
    (void)xuiLabelSetText(view->status,text);
    xgeRenderRequest();
}

static int readCrop(xide_form_window_view* view, double values[8])
{
    for (int i=0; i<geometryCount(view); ++i) {
        const char* text=xuiInputGetText(view->fields[i]);
        char* end;
        double value=text && *text ? strtod(text,&end) : 0;
        double maximum=view->kind==XIDE_FORM_QR_ICON && i==4 ? 4096 : 32768;
        double minimum=view->kind==XIDE_FORM_IMAGE && i%4<2 ? -32768 : 0;
        if ((text && *text && (end==text || *end)) || !isfinite(value) || value<minimum || value>maximum) return 0;
        values[i]=value;
    }
    return 1;
}

static void updateIndicator(xide_form_window_view *view,xui_surface surface,const double values[8])
{
    xui_rect_t crops[2]={0};
    for (int i=0;i<2;++i) {
        const double *r=values+i*4;
        if (lround(r[2])>0 && lround(r[3])>0)
            crops[i]=(xui_rect_t){lround(r[0]),lround(r[1]),lround(r[2]),lround(r[3])};
    }
    (void)uidSelectionSetImage(view->image,view->indicatorKind,surface,crops);
    (void)uidSelectionSetImage(view->diagram,view->indicatorKind,surface,crops);
}

static void updateCrop(xui_widget widget, const char* text, void* user)
{
    (void)widget;
    (void)text;
    xide_form_window_view* view=user;
    double values[8];
    if (view->syncing || !readCrop(view,values)) return;
    if (view->kind==XIDE_FORM_IMAGE) {
        int mode=xuiComboBoxGetSelected(view->mode);
        for (int i=4;i<8;++i) (void)xuiWidgetSetEnabled(view->fields[i],mode==XUI_IMAGE_CUSTOM);
        if (values[2]>0 && values[3]>0)
            (void)xuiImageSetSourceRect(view->image,values[0],values[1],values[0]+values[2],values[1]+values[3]);
        else (void)xuiImageClearSource(view->image);
        if (values[6]>0 && values[7]>0)
            (void)xuiImageSetCustomRect(view->image,values[4],values[5],values[4]+values[6],values[5]+values[7]);
        else (void)xuiImageSetCustomRect(view->image,0,0,0,0);
        (void)xuiImageSetMode(view->image,mode);
        (void)xuiImageSetAlign(view->image,xuiComboBoxGetSelected(view->align[0]),xuiComboBoxGetSelected(view->align[1]));
        (void)xuiImageSetColor(view->image,xuiColorPickerGetColor(view->tint));
        xgeRenderRequest();
        return;
    }
    if (indicatorForm(view->kind)) {
        updateIndicator(view,view->preview,values);
        xgeRenderRequest();
        return;
    }
    if (buttonArtwork(view->kind)) {
        xui_rect_t rect=uidButtonSourceRect(values);
        if (view->kind==XIDE_FORM_BUTTON_PATCHES) {
            int state=view->activeState;
            (void)xuiButtonSetStateVisual(view->image,0,view->buttonVisuals[state].fill,
                view->buttonVisuals[state].width,view->buttonVisuals[state].border);
            (void)xuiButtonSetTextColor(view->image,state==UID_BUTTON_DISABLED ? view->disabledText : view->normalText);
            if (view->preview) {
                uid_button_patch row={.color=xuiColorPickerGetColor(view->tint),.mode=xuiComboBoxGetSelected(view->mode)};
                memcpy(row.crop,values,sizeof(row.crop));
                memcpy(row.slice,values+4,sizeof(row.slice));
                xui_nine_patch_t patch=uidButtonNativePatch(&row,view->preview);
                (void)xuiButtonSetPatch(view->image,0,&patch);
            }
        } else if (view->kind==XIDE_FORM_BUTTON_BADGE) (void)xuiButtonSetBadgeSurface(view->image,view->preview,rect);
        else (void)xuiButtonSetIcon(view->image,view->preview,rect);
        xgeRenderRequest();
        return;
    }
    if (!view->preview) return;
    xui_rect_t rect={0};
    if (lround(values[2])>0 && lround(values[3])>0)
        rect=(xui_rect_t){lround(values[0]),lround(values[1]),lround(values[2]),lround(values[3])};
    int patch=patchKind(view);
    if (isPatch(view)) {
        xui_nine_patch_t nine={.iSize=sizeof(nine),.pSurface=view->preview,.tSrc=rect,
            .tSlice={lround(values[4]),lround(values[5]),lround(values[6]),lround(values[7])},
            .iColor=xuiColorPickerGetColor(view->tint),.iMode=xuiComboBoxGetSelected(view->mode)};
        if (patch==UID_ARTWORK_TRACK) (void)xuiProgressSetTrackPatch(view->image,&nine);
        else (void)xuiProgressSetFillPatch(view->image,&nine);
    } else if (view->kind==XIDE_FORM_BREADCRUMB_ICON) {
        (void)xuiBreadcrumbSetSeparatorIcon(view->image,view->preview,rect,(float)values[4]);
    } else if (view->kind==XIDE_FORM_QR_ICON) {
        (void)xuiQrCodeSetIcon(view->image,view->preview,rect,(float)values[4]);
    } else if (view->kind==XIDE_FORM_PANEL_ICON) {
        (void)xuiPanelSetIcon(view->image,view->preview,rect);
    } else (void)xuiImageSetSource(view->image,rect);
    xgeRenderRequest();
}

static void loadArtworkPreview(xide_form_window_view *view, const char *source)
{
    xui_proxy_t *proxy=&view->app->proxy;
    if (view->preview) proxy->surfaceDestroy(proxy,view->preview);
    view->preview=NULL;
    if (!source || !*source || !proxy->surfaceLoadFile || !proxy->surfaceDestroy) return;
    char *path=xidePathResolve(view->directory,source);
    xerror *previous=xrtTakeError();
    if (path) (void)proxy->surfaceLoadFile(proxy,&view->preview,path,XUI_SURFACE_ALPHA_PREMULTIPLIED);
    xrtErrorFree(xrtTakeError());
    xrtSetErrorTake(previous);
    free(path);
}

static void updatePreview(xide_form_window_view* view)
{
    if (view->atlas) (void)xuiImageSetSurface(view->atlas,NULL);
    if (buttonArtwork(view->kind)) {
        if (view->kind==XIDE_FORM_BUTTON_PATCHES) (void)xuiButtonClearPatch(view->image,0);
        else if (view->kind==XIDE_FORM_BUTTON_BADGE) (void)xuiButtonSetBadgeSurface(view->image,NULL,(xui_rect_t){0});
        else (void)xuiButtonSetIcon(view->image,NULL,(xui_rect_t){0});
    } else if (indicatorForm(view->kind)) updateIndicator(view,NULL,(double[8]){0});
    else if (view->kind==XIDE_FORM_BREADCRUMB_ICON) (void)xuiBreadcrumbSetSeparatorIcon(view->image,NULL,(xui_rect_t){0},0);
    else if (view->kind==XIDE_FORM_QR_ICON) (void)xuiQrCodeSetIcon(view->image,NULL,(xui_rect_t){0},0);
    else if (view->kind==XIDE_FORM_PANEL_ICON) (void)xuiPanelSetIcon(view->image,NULL,(xui_rect_t){0});
    else if (patchKind(view)==UID_ARTWORK_TRACK) (void)xuiProgressClearTrackPatch(view->image);
    else if (patchKind(view)==UID_ARTWORK_FILL) (void)xuiProgressClearFillPatch(view->image);
    else (void)xuiImageSetSurface(view->image,NULL);
    loadArtworkPreview(view,xuiInputGetText(view->source));
    if (view->preview && (view->kind==XIDE_FORM_WINDOW_ICON || view->kind==XIDE_FORM_IMAGE ||
        view->kind==XIDE_FORM_MSGTIP_ICON || view->kind==XIDE_FORM_MSGBOX_ICON || joystickArtwork(view->kind)))
        (void)xuiImageSetSurface(view->image,view->preview);
    if (view->atlas) (void)xuiImageSetSurface(view->atlas,view->preview);
    updateCrop(NULL,NULL,view);
    xgeRenderRequest();
}

static void updateBreadcrumbSeparator(xui_widget widget,const char *text,void *user)
{
    (void)widget;
    xide_form_window_view *view=user;
    if (view->syncing) return;
    (void)xuiBreadcrumbSetSeparator(view->image,text);
    xgeRenderRequest();
}

static void patchTint(xui_widget widget, uint32_t color, void* user)
{
    (void)color;
    updateCrop(widget,NULL,user);
}

static void patchMode(xui_widget widget, int index, int value, void* user)
{
    (void)index;
    (void)value;
    updateCrop(widget,NULL,user);
}

static int applyQrPreviewRange(xide_form_window_view *view,int minimum,int maximum)
{
    int result=xuiQrCodeSetVersionRange(view->image,minimum,maximum);
    if (result==XUI_OK) view->qrPreviewMax=maximum;
    return result;
}

static void refreshQrDraft(xide_form_window_view *view)
{
    if (view->syncing) return;
    int minimum=xuiComboBoxGetSelected(view->fields[0])+1;
    int maximum=xuiComboBoxGetSelected(view->fields[1])+1;
    const char *text=xuiTextEditGetText(view->source);
    size_t length=text ? strlen(text) : 0;
    size_t capacity=uidQrByteCapacity(maximum);
    char message[160];
    int valid=0;
    if (!minimum || !capacity || minimum>maximum) {
        snprintf(message,sizeof(message),"最低版本不能高于最高版本。");
    } else if (length>capacity) {
        snprintf(message,sizeof(message),"%zu / %zu 字节，超出最高版本的容量。",length,capacity);
    } else {
        int expand=maximum>view->qrPreviewMax;
        int result=expand ? applyQrPreviewRange(view,minimum,maximum) : XUI_OK;
        if (!result) result=xuiQrCodeSetValue(view->image,text);
        if (!result && !expand) result=applyQrPreviewRange(view,minimum,maximum);
        valid=result==XUI_OK;
        if (valid) {
            int modules=xuiQrCodeGetModuleCount(view->image);
            snprintf(message,sizeof(message),"%zu / %zu 字节 · 版本 %d · %d × %d 模块",
                length,capacity,xuiQrCodeGetVersion(view->image),modules,modules);
        } else {
            snprintf(message,sizeof(message),"无法生成二维码预览。");
        }
    }
    (void)xuiWidgetSetVisible(view->image,valid);
    (void)xuiWidgetSetEnabled(view->buttons[APPLY],valid);
    status(view,message);
}

static void updateQrValue(xui_widget widget, const char *text, void *user)
{
    (void)widget;
    (void)text;
    refreshQrDraft(user);
}

static void updateQrRange(xui_widget widget, int index, int value, void *user)
{
    (void)widget;
    (void)index;
    (void)value;
    refreshQrDraft(user);
}

static void refreshIcon(xui_widget widget, void* user)
{
    (void)widget;
    updatePreview(user);
}

static void picked(xide_app* app, const char* path, void* user)
{
    (void)app;
    xide_form_window_view* view=user;
    view->picker=NULL;
    if (!path || !xideFormWindowViewIsOpen(view)) return;
    char* relative=xidePathRelative(view->directory,path);
    (void)xuiInputSetText(view->source,relative ? relative : path);
    free(relative);
    updatePreview(view);
}

static int storeButtonPatch(xide_form_window_view *view)
{
    double values[8];
    const char *source=xuiInputGetText(view->source);
    if (!source || strlen(source)>UID_MAX_TEXT || !readCrop(view,values)) return UID_INVALID;
    uid_button_patch next=uidButtonPatchDefault();
    if (*source) {
        next.source=_strdup(source);
        if (!next.source) return UID_ERROR;
        memcpy(next.crop,values,sizeof(next.crop));
        memcpy(next.slice,values+4,sizeof(next.slice));
        next.color=xuiColorPickerGetColor(view->tint);
        next.mode=xuiComboBoxGetSelected(view->mode);
    }
    uid_button_patch *row=&view->patches.items[view->activeState];
    free(row->source);
    *row=next;
    return UID_OK;
}

static void showButtonPatch(xide_form_window_view *view)
{
    const uid_button_patch *row=&view->patches.items[view->activeState];
    view->syncing=1;
    (void)xuiInputSetText(view->source,row->source ? row->source : "");
    for (int i=0;i<8;++i) {
        char text[32];
        snprintf(text,sizeof(text),"%.17g",i<4 ? row->crop[i] : row->slice[i-4]);
        (void)xuiInputSetText(view->fields[i],text);
    }
    (void)xuiComboBoxSetSelected(view->mode,row->mode);
    (void)xuiColorPickerSetColor(view->tint,row->color);
    view->syncing=0;
    updatePreview(view);
}

static void buttonStateChanged(xui_widget widget,int index,int value,void *user)
{
    (void)value;
    xide_form_window_view *view=user;
    if (view->syncing || index<0 || index>=UID_BUTTON_STATES || index==view->activeState) return;
    if (storeButtonPatch(view)!=UID_OK) {
        view->syncing=1;
        (void)xuiComboBoxSetSelected(widget,view->activeState);
        view->syncing=0;
        status(view,"请检查当前状态的裁剪和固定边。");
        return;
    }
    view->activeState=index;
    showButtonPatch(view);
}

int xideFormArtworkPixel(xui_proxy proxy,xui_widget image,xui_surface texture,int worldX,int worldY,
                         int insideOnly,int *x,int *y)
{
    if (!texture || !proxy->surfaceGetDesc) return 0;
    xui_surface_desc_t surface={0};
    if (proxy->surfaceGetDesc(proxy,texture,&surface)!=XUI_OK) return 0;
    xui_rect_t world=xuiWidgetGetWorldRect(image),draw=xuiImageGetDrawRect(image);
    if (draw.fW<=0 || draw.fH<=0 || surface.iWidth<=0 || surface.iHeight<=0) return 0;
    double u=(double)(worldX-world.fX-draw.fX)/draw.fW;
    double v=(double)(worldY-world.fY-draw.fY)/draw.fH;
    if (insideOnly && (u<0 || u>1 || v<0 || v>1)) return 0;
    int width=surface.iWidth<32768 ? surface.iWidth : 32768;
    int height=surface.iHeight<32768 ? surface.iHeight : 32768;
    *x=(int)lround(fmin(width,fmax(0,u*surface.iWidth)));
    *y=(int)lround(fmin(height,fmax(0,v*surface.iHeight)));
    return 1;
}

static int atlasPointer(xui_widget widget,const xui_event_t *event,void *user)
{
    xide_form_window_view *view=user;
    if (event->iType==XUI_EVENT_POINTER_CAPTURE_LOST) { view->cropping=0; return XUI_OK; }
    int start=event->iType==XUI_EVENT_POINTER_DOWN && event->iButton==XUI_POINTER_BUTTON_LEFT;
    int end=event->iType==XUI_EVENT_POINTER_UP && event->iButton==XUI_POINTER_BUTTON_LEFT;
    if (!start && (!view->cropping || (!end && event->iType!=XUI_EVENT_POINTER_MOVE))) return XUI_OK;
    int x,y;
    if (!xideFormArtworkPixel(&view->app->proxy,widget,view->preview,event->fX,event->fY,start,&x,&y)) return XUI_OK;
    if (start) {
        if (xuiSetPointerCapture(view->app->context,widget)!=XUI_OK) return XUI_OK;
        view->cropX=x;
        view->cropY=y;
        view->cropping=1;
        return XUI_EVENT_DISPATCH_STOP;
    }
    if (x!=view->cropX && y!=view->cropY) {
        const int values[]={x<view->cropX ? x : view->cropX,y<view->cropY ? y : view->cropY,
                            abs(x-view->cropX),abs(y-view->cropY)};
        int offset=indicatorForm(view->kind) && xuiComboBoxGetSelected(view->state)==1 ? 4 : 0;
        view->syncing=1;
        for (int i=0;i<4;++i) {
            char number[24];
            snprintf(number,sizeof(number),"%d",values[i]);
            (void)xuiInputSetText(view->fields[offset+i],number);
        }
        view->syncing=0;
        updateCrop(NULL,NULL,view);
    }
    if (end) {
        view->cropping=0;
        xuiReleasePointerCapture(view->app->context,widget);
    }
    return XUI_EVENT_DISPATCH_STOP;
}

static void action(xui_widget widget, void* user)
{
    xide_form_window_view* view=user;
    if (widget==view->buttons[CANCEL]) { (void)xideDialogSetOpen(view->window,0); return; }
    if (widget==view->buttons[BROWSE]) {
        const char* source=xuiInputGetText(view->source);
        char* initial=source && *source ? xidePathResolve(view->directory,source) : NULL;
        if (xideFileDialogChoose(view->app,view->window,XUI_FILE_DIALOG_MODE_OPEN_FILE,"选择图片",
                               "图片|*.png;*.jpg;*.jpeg;*.bmp;*.webp;*.ico|所有文件|*.*",
                               initial ? initial : view->directory,NULL,picked,view))
            view->picker=xideFileDialogCurrent(view->app);
        free(initial);
        return;
    }
    if (widget==view->buttons[CLEAR]) {
        (void)xuiInputSetText(view->source,"");
        for (int i=0; i<geometryCount(view); ++i) (void)xuiInputSetText(view->fields[i],i<4 || !isPatch(view) ? "0" : "4");
        if (view->kind==XIDE_FORM_BUTTON_PATCHES) {
            (void)xuiColorPickerSetColor(view->tint,0xFFFFFFFFu);
            (void)xuiComboBoxSetSelected(view->mode,XUI_NINE_PATCH_STRETCH);
        }
        updatePreview(view);
        return;
    }
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        status(view,"窗体已更新，请重新打开属性表单。");
        return;
    }
    int result;
    if (view->kind==XIDE_FORM_QR_VALUE) {
        result=uidQrSetEncoding(view->model,view->node,xuiTextEditGetText(view->source),
            xuiComboBoxGetSelected(view->fields[0])+1,xuiComboBoxGetSelected(view->fields[1])+1);
    } else if (view->kind==XIDE_FORM_BUTTON_PATCHES) {
        char *json=NULL;
        result=storeButtonPatch(view);
        if (!result) result=uidButtonPatchesWrite(&view->patches,&json);
        if (!result && strcmp(json,view->initialPatches))
            result=uidSetProperty(view->model,view->node,"data.statePatches",uidArray(json));
        uidFree(json);
    } else if (view->kind!=XIDE_FORM_WINDOW_EDGES) {
        const char* path=xuiInputGetText(view->source);
        double crop[8];
        if (!path || strlen(path)>UID_MAX_TEXT || !readCrop(view,crop)) {
            status(view,"请检查图片路径和裁剪坐标。");
            return;
        }
        const uid_artwork_fields* fields=uidArtworkFields(patchKind(view));
        uid_change changes[13]={{view->node,fields->source,uidString(path)}};
        int count=1;
        for (int i=0; i<geometryCount(view); ++i)
            changes[count++]=(uid_change){view->node,geometryKey(view,i),uidNumber(crop[i])};
        if (view->separatorText) {
            const char *separator=xuiInputGetText(view->separatorText);
            if (!separator || strlen(separator)>UID_MAX_TEXT) { status(view,"分隔文字过长。"); return; }
            changes[count++]=(uid_change){view->node,"text.separator",uidString(separator)};
        }
        if (fields->tint) {
            changes[count++]=(uid_change){view->node,fields->tint,uidColor(xuiColorPickerGetColor(view->tint))};
            changes[count++]=(uid_change){view->node,fields->mode,uidNumber(xuiComboBoxGetSelected(view->mode))};
        }
        if (view->kind==XIDE_FORM_IMAGE)
            for (int i=0;i<2;++i)
                changes[count++]=(uid_change){view->node,imageAlignKeys[i],uidNumber(xuiComboBoxGetSelected(view->align[i]))};
        result=UID_OK;
        for (int i=0;!result && i<count;++i) {
            uid_value previous;
            result=uidGetProperty(view->model,view->node,changes[i].property,&previous);
            if (result) break;
            uid_value next=changes[i].value;
            if (next.kind==UID_STRING ? strcmp(next.text,previous.text)!=0 : next.number!=previous.number) {
                result=uidSetProperties(view->model,changes,count);
                break;
            }
        }
    } else {
        int value=0;
        for (int i=0; i<4; ++i)
            if (xuiCheckBoxGetChecked(view->fields[i])) value|=edgeBits[i];
        result=uidSetProperty(view->model,view->node,"behavior.resizeEdges",uidNumber(value));
    }
    if (result==UID_OK) (void)xideDialogSetOpen(view->window,0);
    else status(view,"无法应用属性修改。");
}

static int addButton(xide_form_window_view* view, int index, const char* text)
{
    xui_button_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.sText=text};
    int result=xuiButtonCreate(view->app->context,&view->buttons[index],&desc);
    return result ? result : xuiButtonSetClick(view->buttons[index],action,view);
}

static int addChoice(xide_form_window_view* view, xui_widget* out, const char* label, const char** items, int count,
                     xui_combobox_select_proc select)
{
    xui_combobox_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont};
    int result=xuiComboBoxCreate(view->app->context,out,&desc);
    if (!result) result=xuiComboBoxSetItems(*out,items,count);
    if (!result) result=xuiComboBoxSetSelect(*out,select,view);
    if (!result) result=xuiWidgetSetAccessibleName(*out,label);
    if (!result) result=xideDialogFormField(view->window,label,*out,NULL,NULL);
    return result;
}

static int createAtlas(xide_form_window_view *view,const xui_image_desc_t *desc)
{
    int result=xuiImageCreate(view->app->context,&view->atlas,desc);
    if (!result) result=xuiWidgetSetAccessibleName(view->atlas,"拖动选择图片区域");
    if (!result) result=xuiWidgetSetHitTestVisible(view->atlas,1);
    if (!result) result=xuiWidgetSetEventCallback(view->atlas,atlasPointer,view);
    return result;
}

static int createIcon(xide_form_window_view* view)
{
    xui_context context=view->app->context;
    int patch=isPatch(view);
    int imageForm=view->kind==XIDE_FORM_IMAGE;
    const char* fileLabel=patch ? "贴图文件" : imageForm ? "图片文件" : "图标文件";
    xui_input_desc_t input={.iSize=sizeof(input),.pFont=view->app->uiFont};
    int result=XUI_OK;
    if (view->kind==XIDE_FORM_BREADCRUMB_ICON) {
        result=xuiInputCreate(context,&view->separatorText,&input);
        if (!result) result=xuiWidgetSetAccessibleName(view->separatorText,"分隔文字");
        if (!result) result=xuiInputSetChange(view->separatorText,updateBreadcrumbSeparator,view);
        if (!result) result=xideDialogFormField(view->window,"分隔文字",view->separatorText,NULL,NULL);
    }
    if (!result) result=xuiInputCreate(context,&view->source,&input);
    if (!result) result=xuiWidgetSetAccessibleName(view->source,fileLabel);
    if (!result) result=xuiWidgetSetDefaultAction(view->source,refreshIcon,view);
    if (!result) result=xideDialogFormField(view->window,fileLabel,view->source,NULL,NULL);
    if (!result) result=addButton(view,BROWSE,"选择图片…");
    if (!result) result=addButton(view,CLEAR,"清除图片");
    if (!result) result=xideDialogFormRow(view->window,view->buttons,2,30,0);
    xui_image_desc_t image={.iSize=sizeof(image),.iMode=XUI_IMAGE_CONTAIN,.iColor=0xFFFFFFFFu};
    if (!result && view->kind==XIDE_FORM_BUTTON_PATCHES) {
        const char *states[UID_BUTTON_STATES];
        for (int i=0;i<UID_BUTTON_STATES;++i) states[i]=uidButtonVisuals()[i].label;
        result=addChoice(view,&view->state,"按钮状态",states,UID_BUTTON_STATES,buttonStateChanged);
    }
    int panel=view->kind==XIDE_FORM_PANEL_ICON;
    if (!result && (buttonArtwork(view->kind) || panel)) {
        if (panel) {
            const xui_panel_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.bClipClient=1};
            result=xuiPanelCreate(context,&view->image,&desc);
        } else {
            const xui_button_desc_t button={.iSize=sizeof(button),.pFont=view->app->uiFont,.sText="按钮预览"};
            result=xuiButtonCreate(context,&view->image,&button);
        }
        if (!result) result=xuiWidgetSetAccessibleName(view->image,panel ? "面板标题预览" : "按钮素材预览");
        if (!result) result=createAtlas(view,&image);
        if (!result) result=xideDialogFormText(view->window,"在原图上拖动选择裁剪区域。");
        xui_widget images[]={view->atlas,view->image};
        if (!result) result=xideDialogFormRow(view->window,images,2,110,1);
    } else if (!result && patch) {
        xui_progress_desc_t progress={.iSize=sizeof(progress),.pFont=view->app->uiFont,.fMax=100,.fValue=70};
        result=xuiProgressCreate(context,&view->image,&progress);
    } else if (!result && view->kind==XIDE_FORM_QR_ICON) result=xuiQrCodeCreate(context,&view->image,NULL);
    else if (!result && view->kind==XIDE_FORM_BREADCRUMB_ICON)
        result=uidNavigationCreate(context,view->app->uiFont,UID_NAV_BREADCRUMB,&view->image);
    else if (!result && indicatorForm(view->kind)) {
        result=uidSelectionCreate(context,view->app->uiFont,view->indicatorKind,&view->image);
        if (!result) result=uidSelectionCreate(context,view->app->uiFont,view->indicatorKind,&view->diagram);
        if (!result) result=xuiWidgetSetAccessibleName(view->image,"未选中预览");
        if (!result) result=xuiWidgetSetAccessibleName(view->diagram,"已选中预览");
        xui_widget states[]={view->image,view->diagram};
        if (!result) result=xideDialogFormRow(view->window,states,2,42,0);
        const char *cropStates[]={"未选中","已选中"};
        if (!result) result=addChoice(view,&view->state,"拖动裁剪的状态",cropStates,2,patchMode);
        if (!result) result=createAtlas(view,&image);
        if (!result) result=xideDialogFormBlock(view->window,view->atlas,116,1);
    } else if (!result) result=xuiImageCreate(context,&view->image,&image);
    if (!result && !indicatorForm(view->kind) && !buttonArtwork(view->kind) && !panel)
        result=xideDialogFormBlock(view->window,view->image,patch ? 42 : 110,1);
    const char* const indicatorLabels[]={"未选中 X","未选中 Y","未选中宽度","未选中高度",
        "已选中 X","已选中 Y","已选中宽度","已选中高度"};
    const char* const labels[]={"裁剪 X","裁剪 Y","裁剪宽度","裁剪高度","左固定边","上固定边","右固定边","下固定边"};
    const char* const destinations[]={"目标 X","目标 Y","目标宽度","目标高度"};
    for (int i=0; !result && i<geometryCount(view); ++i) {
        const char* label=indicatorForm(view->kind) ? indicatorLabels[i] :
            view->kind==XIDE_FORM_BREADCRUMB_ICON && i==4 ? "分隔图标尺寸" :
            view->kind==XIDE_FORM_QR_ICON && i==4 ? "图标尺寸（0 为自动）" :
            imageForm && i>=4 ? destinations[i-4] : labels[i];
        input.sPlaceholder=indicatorForm(view->kind) ? label : NULL;
        result=xuiInputCreate(context,&view->fields[i],&input);
        if (!result) result=xuiWidgetSetAccessibleName(view->fields[i],label);
        if (!result) result=xuiInputSetChange(view->fields[i],updateCrop,view);
        if (!result && !indicatorForm(view->kind)) result=xideDialogFormField(view->window,label,view->fields[i],NULL,NULL);
    }
    if (!result && indicatorForm(view->kind)) {
        const char *areas[]={"未选中区域（X / Y / 宽 / 高）","已选中区域（X / Y / 宽 / 高）"};
        for (int i=0;!result && i<2;++i) {
            result=xideDialogFormText(view->window,areas[i]);
            if (!result) result=xideDialogFormRow(view->window,view->fields+i*4,4,30,1);
        }
    }
    if ((patch || imageForm) && !result) {
        xui_color_picker_desc_t tint={.iSize=sizeof(tint),.pFont=view->app->uiFont,.iColor=0xFFFFFFFFu,.bAlphaEnabled=1};
        static const char* patchModes[]={"拉伸","平铺"};
        static const char* imageModes[]={"原始大小","拉伸","适应","裁切填满","仅缩小","自定义区域"};
        static const char* aligns[]={"起点","居中","末端","拉伸"};
        result=xuiColorPickerCreate(context,&view->tint,&tint);
        if (!result) result=xuiColorPickerSetChange(view->tint,patchTint,view);
        if (!result) result=xuiWidgetSetAccessibleName(view->tint,"着色");
        if (!result) result=xideDialogFormField(view->window,"着色",view->tint,NULL,NULL);
        if (!result) result=addChoice(view,&view->mode,patch ? "平铺模式" : "显示模式",
                                      patch ? patchModes : imageModes,patch ? 2 : 6,patchMode);
        if (!result && imageForm) result=addChoice(view,&view->align[0],"水平对齐",aligns,4,patchMode);
        if (!result && imageForm) result=addChoice(view,&view->align[1],"垂直对齐",aligns,4,patchMode);
    }
    return result;
}

static int createQrValue(xide_form_window_view* view)
{
    static const char *versions[]={"1","2","3","4","5","6","7","8","9","10"};
    xui_context context=view->app->context;
    xui_text_edit_desc_t input={.iSize=sizeof(input),.pFont=view->app->uiFont,.bWordWrap=1,.iMaxLength=UID_MAX_TEXT};
    int result=xuiTextEditCreate(context,&view->source,&input);
    if (!result) result=xuiWidgetSetAccessibleName(view->source,"二维码内容");
    if (!result) result=xuiTextEditSetChange(view->source,updateQrValue,view);
    if (!result) result=xideDialogFormBlock(view->window,view->source,102,1);
    if (!result) result=addChoice(view,&view->fields[0],"最低版本",versions,10,updateQrRange);
    if (!result) result=addChoice(view,&view->fields[1],"最高版本",versions,10,updateQrRange);
    if (!result) result=xuiQrCodeCreate(context,&view->image,NULL);
    if (!result) result=xuiWidgetCreate(context,&view->diagram);
    if (!result) result=xuiWidgetSetLayoutType(view->diagram,XUI_LAYOUT_DOCK);
    if (!result) result=xuiWidgetSetDock(view->image,XUI_DOCK_FILL);
    if (!result) result=xuiWidgetAddChild(view->diagram,view->image);
    if (!result) result=xideDialogFormBlock(view->window,view->diagram,210,1);
    return result;
}

static int createEdges(xide_form_window_view* view)
{
    xui_context context=view->app->context;
    const char* const labels[]={"左边","上边","右边","下边"};
    int result=XUI_OK;
    for (int i=0; !result && i<4; ++i) {
        xui_checkbox_desc_t check={.iSize=sizeof(check),.pFont=view->app->uiFont,.sText=labels[i],
                                   .fIndicatorSize=16,.fGap=8,.bUseBuiltinAtlas=1};
        result=xuiCheckBoxCreate(context,&view->fields[i],&check);
    }
    xui_panel_desc_t panel={.iSize=sizeof(panel),.pFont=view->app->uiFont,.sTitle="窗口"};
    if (!result) result=xuiPanelCreate(context,&view->diagram,&panel);
    if (!result) result=xideDialogFormRow(view->window,&view->fields[1],1,28,0);
    xui_widget row[]={view->fields[0],view->diagram,view->fields[2]};
    if (!result) result=xideDialogFormRow(view->window,row,3,79,0);
    if (!result) result=xideDialogFormRow(view->window,&view->fields[3],1,28,0);
    return result;
}

static int createView(xide_form_window_view* view)
{
    static const char* const titles[]={"窗口缩放边","窗口标题图标","二维码中心图标","进度条轨道九宫格","进度条填充九宫格",
        "二维码内容和版本","图片","提示图标","消息框图标","路径分隔符","未选中与已选中指示器","关闭与开启指示器",
        "摇杆底盘图片","摇杆活动底盘图片","摇杆头图片","活动摇杆头图片","摇杆波纹图片",
        "按钮图标","按钮徽标","按钮状态贴图","复选框状态图","面板标题图标"};
    int edges=view->kind==XIDE_FORM_WINDOW_EDGES;
    int height=edges ? 300 : view->kind==XIDE_FORM_WINDOW_ICON || view->kind==XIDE_FORM_MSGTIP_ICON || view->kind==XIDE_FORM_MSGBOX_ICON ? 474 :
        view->kind==XIDE_FORM_IMAGE || view->kind==XIDE_FORM_BUTTON_PATCHES ? 730 : view->kind==XIDE_FORM_QR_VALUE ? 580 :
        indicatorForm(view->kind) ? 620 : buttonArtwork(view->kind) || view->kind==XIDE_FORM_PANEL_ICON ? 560 : isPatch(view) ? 676 : 490;
    int result=xideDialogCreate(view->app,&view->window,titles[view->kind],edges ? 420 : 600,height,16);
    if (!result) result=xideDialogFormBegin(view->window,edges ? 365 : 535,height-60);
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=view->app->uiFont,.sText=""};
    if (!result) result=xuiLabelCreate(view->app->context,&view->status,&label);
    if (!result && view->kind==XIDE_FORM_QR_VALUE) result=xuiWidgetSetAccessibleName(view->status,"二维码验证状态");
    if (!result) result=xideDialogFormBlock(view->window,view->status,24,0);
    if (!result) result=edges ? createEdges(view) : view->kind==XIDE_FORM_QR_VALUE ? createQrValue(view) : createIcon(view);
    if (!result) result=addButton(view,CANCEL,"取消");
    if (!result) result=addButton(view,APPLY,"应用");
    if (!result) result=xideDialogFormActions(view->window,view->buttons+CANCEL,2);
    return result ? result : xideDialogFormEnd(view->window);
}

static double propertyNumber(const xide_form_window_view* view, const char* key, double fallback)
{
    uid_value value;
    return uidGetProperty(view->model,view->node,key,&value)==UID_OK ? value.number : fallback;
}

static int configureQrPreview(xide_form_window_view* view)
{
    int result=xuiQrCodeSetValue(view->image,"");
    if (!result) result=applyQrPreviewRange(view,(int)propertyNumber(view,"behavior.minVersion",1),
        (int)propertyNumber(view,"behavior.maxVersion",10));
    if (!result) result=xuiQrCodeSetPadding(view->image,(float)propertyNumber(view,"metrics.padding",8));
    if (!result) result=xuiQrCodeSetColors(view->image,(uint32_t)propertyNumber(view,"appearance.foregroundColor",0x111827FFu),
        (uint32_t)propertyNumber(view,"appearance.backgroundColor",0xFFFFFFFFu));
    return result;
}

static int configureQrDraftIcon(xide_form_window_view *view)
{
    uid_value source;
    if (uidGetProperty(view->model,view->node,"data.iconSource",&source)!=UID_OK) return UID_INVALID;
    int result=xuiQrCodeSetIcon(view->image,NULL,(xui_rect_t){0},0);
    if (result) return result;
    loadArtworkPreview(view,source.text);
    if (!view->preview) return XUI_OK;
    xui_rect_t crop={lround(propertyNumber(view,"icon.x",0)),lround(propertyNumber(view,"icon.y",0)),
        lround(propertyNumber(view,"icon.w",0)),lround(propertyNumber(view,"icon.h",0))};
    if (!crop.fW || !crop.fH) crop=(xui_rect_t){0};
    return xuiQrCodeSetIcon(view->image,view->preview,crop,(float)propertyNumber(view,"metrics.iconSize",0));
}

static int configureButtonPreview(xide_form_window_view *view)
{
    uid_value value;
    int result=uidGetProperty(view->model,view->node,"text",&value);
    if (!result) result=xuiButtonSetText(view->image,value.text);
    if (!result) result=uidGetProperty(view->model,view->node,"textColor",&value);
    if (!result) result=xuiButtonSetTextColor(view->image,(uint32_t)value.number);
    if (!result) result=uidButtonApply(view->image,view->model,view->node,1);
    if (!result) result=xuiWidgetSetHitTestVisible(view->image,0);
    if (!result) result=xuiWidgetSetFocusable(view->image,0);
    if (!result && view->kind==XIDE_FORM_BUTTON_BADGE) result=xuiButtonSetBadgeVisible(view->image,1);
    if (!result && view->kind==XIDE_FORM_BUTTON_PATCHES) {
        result=xuiButtonSetSelectable(view->image,0);
        for (int i=0;!result && i<UID_BUTTON_STATES;++i)
            result=xuiButtonGetStateVisual(view->image,uidButtonVisuals()[i].state,
                &view->buttonVisuals[i].fill,&view->buttonVisuals[i].width,&view->buttonVisuals[i].border);
        view->normalText=xuiButtonGetTextColor(view->image);
        view->disabledText=xuiButtonGetDisabledTextColor(view->image);
    }
    return result;
}

int xideFormWindowViewOpen(xide_form_window_view** owner, xide_app* app, uid_document* model, uid_id node,
                           int kind, const char* formPath, xui_widget focus)
{
    if (kind<0 || kind>=XIDE_FORM_ARTWORK_COUNT) return UID_INVALID;
    if (xideFormWindowViewIsOpen(*owner)) return UID_BUSY;
    if (buttonArtwork(kind) || kind==XIDE_FORM_PANEL_ICON) { xideFormWindowViewDestroy(*owner); *owner=NULL; }
    xide_form_window_view* view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        view->kind=kind;
        if (indicatorForm(kind)) {
            view->indicatorKind=kind==XIDE_FORM_CHECKBOX_INDICATOR ? UID_SELECTION_CHECKBOX :
                kind==XIDE_FORM_TOGGLE_INDICATOR ? UID_SELECTION_TOGGLE : UID_SELECTION_RADIO;
        }
        if (createView(view)!=XUI_OK) { xideFormWindowViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    view->model=model;
    view->node=node;
    view->modelId=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    if (buttonArtwork(kind)) {
        int result=configureButtonPreview(view);
        if (result) return result;
    }
    if (kind==XIDE_FORM_PANEL_ICON) {
        uid_value title;
        int result=uidGetProperty(model,node,"text",&title);
        if (!result) result=xuiPanelSetTitle(view->image,title.text);
        if (!result) result=uidPanelApply(view->image,model,node,1);
        xui_style_property_t styles[UID_PANEL_INLINE_LIMIT];
        int count=uidPanelInlineStyles(model,node,1,styles);
        if (!result) result=uidCommonApply(view->image,model,node,1,1,styles,count);
        if (!result) result=uidPanelTitlePreview(view->image,model,node);
        if (!result) result=xuiWidgetSetHitTestVisible(view->image,0);
        if (result) return result;
    }
    if (indicatorForm(kind)) {
        int result=uidSelectionApply(view->image,model,node,view->indicatorKind,1);
        if (!result) result=uidSelectionApply(view->diagram,model,node,view->indicatorKind,1);
        if (result) return result;
        (void)xuiComboBoxSetSelected(view->state,0);
        if (view->indicatorKind==UID_SELECTION_CHECKBOX) {
            (void)xuiCheckBoxSetText(view->image,"未选中");
            (void)xuiCheckBoxSetText(view->diagram,"已选中");
            (void)xuiCheckBoxSetChecked(view->image,0);
            (void)xuiCheckBoxSetChecked(view->diagram,1);
        } else if (view->indicatorKind==UID_SELECTION_TOGGLE) {
            (void)xuiToggleSetText(view->image,"未选中");
            (void)xuiToggleSetText(view->diagram,"已选中");
            (void)xuiToggleSetChecked(view->image,0);
            (void)xuiToggleSetChecked(view->diagram,1);
        } else {
            (void)xuiRadioSetText(view->image,"未选中");
            (void)xuiRadioSetText(view->diagram,"已选中");
            (void)xuiRadioSetChecked(view->image,0);
            (void)xuiRadioSetChecked(view->diagram,1);
        }
        (void)xuiWidgetSetHitTestVisible(view->image,0);
        (void)xuiWidgetSetHitTestVisible(view->diagram,0);
    }
    uid_value value;
    if (kind==XIDE_FORM_QR_VALUE) {
        free(view->directory);
        view->directory=xidePathDirectory(formPath);
        if (!view->directory) return UID_ERROR;
        if (uidGetProperty(model,node,"data.value",&value)!=UID_OK || configureQrPreview(view)!=XUI_OK) return UID_INVALID;
        if (configureQrDraftIcon(view)!=XUI_OK) return UID_INVALID;
        view->syncing=1;
        (void)xuiTextEditSetText(view->source,value.text);
        (void)xuiComboBoxSetSelected(view->fields[0],(int)propertyNumber(view,"behavior.minVersion",1)-1);
        (void)xuiComboBoxSetSelected(view->fields[1],(int)propertyNumber(view,"behavior.maxVersion",10)-1);
        view->syncing=0;
        refreshQrDraft(view);
    } else if (kind==XIDE_FORM_BUTTON_PATCHES) {
        view->directory=xidePathDirectory(formPath);
        if (!view->directory) return UID_ERROR;
        int result=uidButtonPatchesGet(model,node,&view->patches);
        if (!result) result=uidButtonPatchesWrite(&view->patches,&view->initialPatches);
        if (result) return result;
        (void)xuiComboBoxSetSelected(view->state,UID_BUTTON_NORMAL);
        showButtonPatch(view);
        status(view,"没有设置图片的状态使用按钮颜色。");
    } else if (kind!=XIDE_FORM_WINDOW_EDGES) {
        free(view->directory);
        view->directory=xidePathDirectory(formPath);
        const uid_artwork_fields* fields=uidArtworkFields(patchKind(view));
        if (uidGetProperty(model,node,fields->source,&value)!=UID_OK) return UID_INVALID;
        if (kind==XIDE_FORM_QR_ICON) {
            uid_value content;
            if (uidGetProperty(model,node,"data.value",&content)!=UID_OK || configureQrPreview(view)!=XUI_OK ||
                xuiQrCodeSetValue(view->image,content.text)!=XUI_OK) return UID_INVALID;
        }
        if (kind==XIDE_FORM_BREADCRUMB_ICON &&
            uidNavigationStyle(view->image,model,node,UID_NAV_BREADCRUMB,1,0)!=XUI_OK) return UID_INVALID;
        view->syncing=1;
        (void)xuiInputSetText(view->source,value.text);
        if (view->separatorText) {
            uid_value separator;
            if (uidGetProperty(model,node,"text.separator",&separator)!=UID_OK) { view->syncing=0; return UID_INVALID; }
            (void)xuiInputSetText(view->separatorText,separator.text);
        }
        for (int i=0; i<geometryCount(view); ++i) {
            char text[32];
            if (uidGetProperty(model,node,geometryKey(view,i),&value)!=UID_OK) { view->syncing=0; return UID_INVALID; }
            snprintf(text,sizeof(text),"%.17g",value.number);
            (void)xuiInputSetText(view->fields[i],text);
        }
        if (fields->mode) {
            (void)xuiComboBoxSetSelected(view->mode,(int)propertyNumber(view,fields->mode,0));
            (void)xuiColorPickerSetColor(view->tint,(uint32_t)propertyNumber(view,fields->tint,0xFFFFFFFFu));
        }
        if (kind==XIDE_FORM_IMAGE)
            for (int i=0;i<2;++i)
                (void)xuiComboBoxSetSelected(view->align[i],(int)propertyNumber(view,imageAlignKeys[i],1));
        view->syncing=0;
        updatePreview(view);
        status(view,"裁剪宽度或高度为 0 时使用整张图片。");
    } else {
        if (uidGetProperty(model,node,"behavior.resizeEdges",&value)!=UID_OK) return UID_INVALID;
        for (int i=0; i<4; ++i) (void)xuiCheckBoxSetChecked(view->fields[i],((int)value.number&edgeBits[i])!=0);
        status(view,"勾选可通过拖动调整大小的边。");
    }
    (void)xideDialogSetFocusRestore(view->window,focus);
    return xideDialogSetOpen(view->window,1)==XUI_OK ? UID_OK : UID_ERROR;
}

int xideFormWindowViewIsOpen(const xide_form_window_view* view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormWindowViewDestroy(xide_form_window_view* view)
{
    if (!view) return;
    if (view->picker && view->picker==xideFileDialogCurrent(view->app)) xideFileDialogDestroy(view->app);
    for (int i=0; i<8; ++i)
        if (view->fields[i] && !xuiWidgetGetParent(view->fields[i])) (void)xuiWidgetDestroy(view->fields[i]);
    for (int i=0; i<BUTTONS; ++i)
        if (view->buttons[i] && !xuiWidgetGetParent(view->buttons[i])) (void)xuiWidgetDestroy(view->buttons[i]);
    xui_widget extras[]={view->status,view->source,view->image,view->diagram,view->separatorText,view->mode,view->tint,
        view->align[0],view->align[1],view->atlas,view->state};
    for (unsigned i=0; i<sizeof(extras)/sizeof(*extras); ++i)
        if (extras[i] && !xuiWidgetGetParent(extras[i])) (void)xuiWidgetDestroy(extras[i]);
    if (view->window) xideDialogDestroy(view->window);
    if (view->preview) view->app->proxy.surfaceDestroy(&view->app->proxy,view->preview);
    uidButtonPatchesClear(&view->patches);
    uidFree(view->initialPatches);
    free(view->directory);
    free(view);
}
