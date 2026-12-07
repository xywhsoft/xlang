#include "ui/form_markdown_view.h"
#include "ui/dialog.h"
#include <stdlib.h>
#include <string.h>

struct xide_form_markdown_view {
    uid_document *model;
    uid_id node;
    uint64_t identity,revision;
    int kind,syncing;
    float initial_zoom_field;
    double initial_zoom;
    xui_widget window,source,preview,mode,zoom,read_only,status,cancel,apply;
};

static void status(xide_form_markdown_view *view,const char *text)
{
    (void)xuiLabelSetText(view->status,text);
    xgeRenderRequest();
}

static int load_preview(xide_form_markdown_view *view,const char *text)
{
    xui_document document=xuiDocumentViewGetDocument(view->preview);
    size_t length=strlen(text);
    if (length>UID_MAX_TEXT) {
        status(view,"Markdown 内容超过窗体属性的长度上限。");
        return UID_LIMIT;
    }
    int result=xuiDocumentLoadMarkdown(document,text,length);
    status(view,result ? "无法更新 Markdown 预览。" : "按住 Alt 滚动鼠标滚轮可调整画布上的文档缩放。");
    return result;
}

static void source_changed(xui_widget widget,const char *text,void *user)
{
    (void)widget;
    xide_form_markdown_view *view=user;
    if (!view->syncing) (void)load_preview(view,text);
}

static void mode_changed(xui_widget widget,int index,int value,void *user)
{
    (void)widget;
    (void)value;
    xide_form_markdown_view *view=user;
    if (view->syncing || index<0 || index>2) return;
    if (xuiDocumentViewSetMode(view->preview,(uint32_t)(XUI_DOC_VISUAL+index)))
        status(view,"无法切换文档显示模式。");
    else xgeRenderRequest();
}

static void zoom_changed(xui_widget widget,float zoom,void *user)
{
    (void)widget;
    xide_form_markdown_view *view=user;
    if (view->syncing) return;
    if (xuiDocumentViewSetZoom(view->preview,zoom)) status(view,"无法调整文档缩放。");
    else xgeRenderRequest();
}

static void cancel(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_markdown_view *view=user;
    (void)xuiComboBoxClose(view->mode);
    (void)xideDialogSetOpen(view->window,0);
}

static void apply(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_markdown_view *view=user;
    if (!uidAcceptResult(view->model,view->identity,view->revision)) {
        status(view,"窗体已更新，请重新打开 Markdown 编辑器。");
        return;
    }
    if (xuiNumericInputCommit(view->zoom)) {
        status(view,"请输入有效的文档缩放。");
        return;
    }
    const char *text=xuiTextEditGetText(view->source);
    if (load_preview(view,text)) return;
    float zoom=xuiNumericInputGetValue(view->zoom);
    double authored_zoom=zoom==view->initial_zoom_field ? view->initial_zoom : strtod(xuiNumericInputGetText(view->zoom),NULL);
    int read_only=view->kind==UID_MARKDOWN_EDITOR && xuiCheckBoxGetChecked(view->read_only);
    const uid_change changes[]={
        {view->node,"data.markdown",uidString(text)},
        {view->node,"behavior.displayMode",uidNumber(XUI_DOC_VISUAL+xuiComboBoxGetSelected(view->mode))},
        {view->node,"value.documentZoom",uidNumber(authored_zoom)},
        {view->node,"behavior.readonly",uidBool(read_only)}
    };
    if (uidSetProperties(view->model,changes,view->kind==UID_MARKDOWN_EDITOR ? 4 : 3))
        status(view,"无法保存 Markdown 文档属性。");
    else cancel(NULL,view);
}

#define TRY(CALL) do { int result_=(CALL); if (result_) return result_; } while (0)
static int build(xide_form_markdown_view *view,xide_app *app)
{
    TRY(xideDialogCreate(app,&view->window,"编辑 Markdown 文档",1000,660,14));
    TRY(xideDialogSetCancel(view->window,cancel,view));
    TRY(xideDialogFormBegin(view->window,948,585));
    const xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=app->uiFont};
    const char *labels[]={"排版预览","Markdown 源码","实时 Markdown"};
    TRY(xuiComboBoxCreate(app->context,&view->mode,&combo));
    TRY(xuiComboBoxSetItems(view->mode,labels,3));
    TRY(xuiComboBoxSetSelect(view->mode,mode_changed,view));
    TRY(xuiWidgetSetAccessibleName(view->mode,"文档显示模式"));
    TRY(xideDialogFormField(view->window,"显示模式",view->mode,NULL,NULL));
    const xui_numeric_input_desc_t zoom={.iSize=sizeof(zoom),.pFont=app->uiFont,
        .fMin=UID_MARKDOWN_ZOOM_MIN,.fMax=UID_MARKDOWN_ZOOM_MAX,.fStep=.1f,.fValue=1,.iPrecision=4};
    TRY(xuiNumericInputCreate(app->context,&view->zoom,&zoom));
    TRY(xuiNumericInputSetChange(view->zoom,zoom_changed,view));
    TRY(xuiWidgetSetAccessibleName(view->zoom,"文档缩放"));
    TRY(xideDialogFormField(view->window,"文档缩放",view->zoom,NULL,NULL));
    const xui_checkbox_desc_t readonly={.iSize=sizeof(readonly),.pFont=app->uiFont,.sText="运行时只读",.bUseBuiltinAtlas=1};
    TRY(xuiCheckBoxCreate(app->context,&view->read_only,&readonly));
    TRY(xideDialogFormBlock(view->window,view->read_only,26,0));

    const xui_label_desc_t source_label={.iSize=sizeof(source_label),.pFont=app->uiFont,.sText="Markdown 源码"};
    const xui_label_desc_t view_label={.iSize=sizeof(view_label),.pFont=app->uiFont,.sText="原生预览"};
    xui_widget labels_row[2]={0};
    int result=xuiLabelCreate(app->context,&labels_row[0],&source_label);
    if (!result) result=xuiLabelCreate(app->context,&labels_row[1],&view_label);
    if (!result) result=xideDialogFormRow(view->window,labels_row,2,25,1);
    if (result) {
        for (size_t i=0;i<2;++i)
            if (labels_row[i] && !xuiWidgetGetParent(labels_row[i])) (void)xuiWidgetDestroy(labels_row[i]);
        return result;
    }
    const xui_text_edit_desc_t edit={.iSize=sizeof(edit),.pFont=app->uiFont,.iMaxLength=UID_MAX_TEXT};
    TRY(xuiTextEditCreate(app->context,&view->source,&edit));
    TRY(xuiWidgetSetAccessibleName(view->source,"Markdown 源码"));
    TRY(xuiTextEditSetChange(view->source,source_changed,view));
    const uid_markdown initial={.text="",.mode=XUI_DOC_VISUAL,.zoom=1};
    TRY(uidMarkdownCreate(app->context,app->uiFont,UID_MARKDOWN_VIEW,&initial,1,&view->preview));
    TRY(xuiWidgetSetAccessibleName(view->preview,"Markdown 原生预览"));
    const xui_widget panes[]={view->source,view->preview};
    TRY(xideDialogFormRow(view->window,panes,2,385,1));
    const xui_label_desc_t label={.iSize=sizeof(label),.pFont=app->uiFont};
    TRY(xuiLabelCreate(app->context,&view->status,&label));
    TRY(xideDialogFormBlock(view->window,view->status,26,0));
    const xui_button_desc_t close={.iSize=sizeof(close),.pFont=app->uiFont,.sText="取消"};
    const xui_button_desc_t confirm={.iSize=sizeof(confirm),.pFont=app->uiFont,.sText="应用"};
    TRY(xuiButtonCreate(app->context,&view->cancel,&close));
    TRY(xuiButtonCreate(app->context,&view->apply,&confirm));
    TRY(xuiButtonSetClick(view->cancel,cancel,view));
    TRY(xuiButtonSetClick(view->apply,apply,view));
    const xui_widget buttons[]={view->cancel,view->apply};
    TRY(xideDialogFormActions(view->window,buttons,2));
    return xideDialogFormEnd(view->window);
}

int xideFormMarkdownViewOpen(xide_form_markdown_view **owner,xide_app *app,uid_document *document,
                             uid_id node,int kind,xui_widget focus)
{
    xide_form_markdown_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        int result=build(view,app);
        if (result) { xideFormMarkdownViewDestroy(view); return result; }
        *owner=view;
    }
    if (xideFormMarkdownViewIsOpen(view)) return UID_BUSY;
    view->model=document;
    view->node=node;
    view->kind=kind;
    view->identity=uidDocumentId(document);
    view->revision=uidDocumentRevision(document);
    uid_markdown settings=uidMarkdownGet(document,node,kind);
    view->syncing=1;
    int result=xuiWidgetSetVisible(view->read_only,kind==UID_MARKDOWN_EDITOR);
    if (!result) result=xuiCheckBoxSetChecked(view->read_only,settings.read_only);
    if (!result) result=xuiTextEditSetText(view->source,settings.text);
    if (!result) result=xuiComboBoxSetSelected(view->mode,(int)settings.mode-XUI_DOC_VISUAL);
    if (!result) result=xuiNumericInputSetValue(view->zoom,(float)settings.zoom);
    if (!result) result=load_preview(view,settings.text);
    if (!result) result=xuiDocumentViewSetMode(view->preview,settings.mode);
    if (!result) result=xuiDocumentViewSetZoom(view->preview,(float)settings.zoom);
    view->initial_zoom_field=xuiNumericInputGetValue(view->zoom);
    view->initial_zoom=settings.zoom;
    view->syncing=0;
    if (result) return result;
    TRY(xideDialogSetFocusRestore(view->window,focus));
    return xideDialogSetOpen(view->window,1);
}
#undef TRY

int xideFormMarkdownViewIsOpen(const xide_form_markdown_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormMarkdownViewDestroy(xide_form_markdown_view *view)
{
    if (!view) return;
    const xui_widget widgets[]={view->source,view->preview,view->mode,view->zoom,view->read_only,
                                view->status,view->cancel,view->apply};
    for (size_t i=0;i<sizeof(widgets)/sizeof(*widgets);++i)
        if (widgets[i] && !xuiWidgetGetParent(widgets[i])) (void)xuiWidgetDestroy(widgets[i]);
    xideDialogDestroy(view->window);
    free(view);
}
