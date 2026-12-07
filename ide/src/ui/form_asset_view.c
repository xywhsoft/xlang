#include "ui/form_asset_view.h"
#include "designer/uid/uidesign.h"
#include "platform/path.h"
#include "ui/dialog.h"
#include "ui/file_dialog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct xide_form_asset_view {
    xide_app *app;
    xui_widget window,path,preview,status,browse,clear,cancel,apply;
    xui_surface surface;
    xui_file_dialog picker;
    char *directory,*filter;
    size_t maxBytes;
    int image;
    xide_form_asset_apply_proc applyPath;
    void *user;
};

int xideFormAssetViewIsOpen(const xide_form_asset_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

static void status(xide_form_asset_view *view,const char *message)
{
    (void)xuiLabelSetText(view->status,message);
    xgeRenderRequest();
}

static void clearPreview(xide_form_asset_view *view)
{
    if (!view->surface) return;
    (void)xuiImageSetSurface(view->preview,NULL);
    view->app->proxy.surfaceDestroy(&view->app->proxy,view->surface);
    view->surface=NULL;
}

void xideFormAssetViewClose(xide_form_asset_view *view)
{
    if (!view) return;
    if (view->picker && view->picker==xideFileDialogCurrent(view->app)) xideFileDialogDestroy(view->app);
    view->picker=NULL;
    clearPreview(view);
    if (view->window) (void)xideDialogSetOpen(view->window,0);
}

void xideFormAssetViewDestroy(xide_form_asset_view *view)
{
    if (!view) return;
    xideFormAssetViewClose(view);
    const xui_widget controls[]={view->path,view->preview,view->status,view->browse,view->clear,view->cancel,view->apply};
    for (size_t i=0;i<sizeof(controls)/sizeof(*controls);++i)
        if (controls[i] && !xuiWidgetGetParent(controls[i])) (void)xuiWidgetDestroy(controls[i]);
    if (view->window) xideDialogDestroy(view->window);
    free(view->directory);
    free(view->filter);
    free(view);
}

static void refresh(xide_form_asset_view *view)
{
    const char *text=xuiInputGetText(view->path);
    clearPreview(view);
    const char *message=view->image ? "尚未选择图片。" : "尚未选择文件。";
    if (text && *text) {
        char *path=xidePathResolve(view->directory,text);
        if (!path || !xidePathExists(path) || xidePathIsDirectory(path)) message="当前路径在本机找不到文件。";
        else if (!view->image) message="已找到文件。";
        else {
            xui_proxy proxy=&view->app->proxy;
            message="无法预览此图片。";
            if (proxy->surfaceLoadFile && proxy->surfaceDestroy &&
                proxy->surfaceLoadFile(proxy,&view->surface,path,XUI_SURFACE_ALPHA_PREMULTIPLIED)==XUI_OK &&
                xuiImageSetSurface(view->preview,view->surface)==XUI_OK) message="";
            else clearPreview(view);
        }
        free(path);
    }
    status(view,message);
}

static void pathChanged(xui_widget widget,const char *text,void *user)
{
    (void)widget;
    (void)text;
    xide_form_asset_view *view=user;
    if (xideFormAssetViewIsOpen(view)) refresh(view);
}

static void picked(xide_app *app,const char *path,void *user)
{
    (void)app;
    xide_form_asset_view *view=user;
    view->picker=NULL;
    if (!path || !xideFormAssetViewIsOpen(view)) return;
    if (strlen(path)<=view->maxBytes && xuiInputSetText(view->path,path)==XUI_OK) refresh(view);
    else status(view,"无法使用所选路径，请检查路径长度。");
}

static void cancel(xui_widget widget,void *user)
{
    (void)widget;
    xideFormAssetViewClose(user);
}

static void action(xui_widget widget,void *user)
{
    xide_form_asset_view *view=user;
    if (!xideFormAssetViewIsOpen(view)) return;
    const char *text=xuiInputGetText(view->path);
    if (widget==view->browse) {
        char *initial=text && *text ? xidePathResolve(view->directory,text) : NULL;
        if (xideFileDialogChoose(view->app,view->window,XUI_FILE_DIALOG_MODE_OPEN_FILE,
            view->image ? "选择示例图片" : "选择示例文件",view->filter,
            initial ? initial : view->directory,NULL,picked,view))
            view->picker=xideFileDialogCurrent(view->app);
        free(initial);
        return;
    }
    if (widget==view->clear) {
        (void)xuiInputSetText(view->path,"");
        refresh(view);
        return;
    }
    if (strlen(text)<=view->maxBytes && view->applyPath(text,view->user)==UID_OK) xideFormAssetViewClose(view);
    else status(view,"无法保存路径，请检查路径长度。");
}

static int build(xide_form_asset_view *view,const xide_form_asset_desc *desc)
{
    xide_app *app=view->app;
    const char *title=desc->title ? desc->title : view->image ? "编辑示例图片" : "编辑示例文件";
    int result=xideDialogCreate(app,&view->window,title,454,view->image ? 344 : 186,16);
    if (!result) result=xideDialogFormBegin(view->window,380,view->image ? 270 : 154);
    const xui_input_desc_t field={.iSize=sizeof(field),.pFont=app->uiFont,.sText=desc->path};
    if (!result) result=xuiInputCreate(app->context,&view->path,&field);
    if (!result) result=xuiWidgetSetAccessibleName(view->path,"资源路径");
    if (!result) result=xideDialogFormField(view->window,"路径",view->path,NULL,NULL);
    if (!result && view->image) {
        const xui_image_desc_t image={.iSize=sizeof(image),.iMode=XUI_IMAGE_CONTAIN};
        result=xuiImageCreate(app->context,&view->preview,&image);
        if (!result) result=xuiWidgetSetAccessibleName(view->preview,"示例图片预览");
    }
    const xui_label_desc_t label={.iSize=sizeof(label),.pFont=app->uiFont};
    if (!result) result=xuiLabelCreate(app->context,&view->status,&label);
    xui_widget *buttons[]={&view->browse,&view->clear,&view->cancel,&view->apply};
    const char *captions[]={desc->action && *desc->action ? desc->action : "浏览…","清空","取消","确定"};
    for (size_t i=0;!result && i<sizeof(buttons)/sizeof(*buttons);++i) {
        const xui_button_desc_t button={.iSize=sizeof(button),.pFont=app->uiFont,.sText=captions[i]};
        result=xuiButtonCreate(app->context,buttons[i],&button);
        if (!result) result=xuiButtonSetClick(*buttons[i],i==2 ? cancel : action,view);
    }
    xui_widget tools[]={view->browse,view->clear};
    xui_widget actions[]={view->cancel,view->apply};
    if (!result) result=xuiWidgetSetAccessibleName(view->browse,"浏览资源");
    if (!result) result=xuiButtonSetSemantic(view->apply,XUI_BUTTON_SEMANTIC_PRIMARY);
    if (!result) result=xideDialogFormRow(view->window,tools,2,30,0);
    if (!result && view->preview) result=xideDialogFormBlock(view->window,view->preview,156,1);
    if (!result) result=xideDialogFormBlock(view->window,view->status,24,0);
    if (!result) result=xideDialogFormActions(view->window,actions,2);
    if (!result) result=xideDialogFormEnd(view->window);
    if (!result) result=xuiInputSetChange(view->path,pathChanged,view);
    if (!result) result=xuiWidgetSetDefaultAction(view->path,action,view);
    return result ? result : xideDialogSetCancel(view->window,cancel,view);
}

static char *namedFilter(const xide_form_asset_desc *desc)
{
    const char *filter=desc->filter;
    if (!filter || !*filter) filter=desc->image ?
        "图片|*.png;*.jpg;*.jpeg;*.bmp;*.webp;*.ico|所有文件|*.*" : "所有文件|*.*";
    if (strchr(filter,'|')) return _strdup(filter);
    size_t bytes=strlen(filter)+sizeof("文件|");
    char *named=malloc(bytes);
    if (named) snprintf(named,bytes,"文件|%s",filter);
    return named;
}

int xideFormAssetViewOpen(xide_form_asset_view **owner,xide_app *app,const xide_form_asset_desc *desc,
    xide_form_asset_apply_proc apply,void *user)
{
    if (xideFormAssetViewIsOpen(*owner)) return UID_BUSY;
    xideFormAssetViewDestroy(*owner);
    *owner=NULL;
    xide_form_asset_view *view=calloc(1,sizeof(*view));
    if (!view) return UID_ERROR;
    view->app=app;
    view->applyPath=apply;
    view->user=user;
    view->image=desc->image;
    view->maxBytes=desc->maxBytes;
    view->directory=desc->directory ? _strdup(desc->directory) : NULL;
    view->filter=namedFilter(desc);
    int result=(!desc->directory || view->directory) && view->filter ? build(view,desc) : UID_ERROR;
    if (!result) result=xideDialogSetFocusRestore(view->window,desc->focus);
    if (!result) result=xideDialogSetOpen(view->window,1);
    if (result) {
        xideFormAssetViewDestroy(view);
        return result;
    }
    *owner=view;
    refresh(view);
    (void)xuiSetFocusWidget(app->context,view->path);
    return UID_OK;
}
