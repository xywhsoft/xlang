#include "ui/form_text_view.h"
#include "ui/dialog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct xide_form_text_view {
    uid_document *model;
    uid_id nodes[UID_MAX_NODES];
    int count;
    const char *key;
    uint64_t identity,revision;
    xide_form_text_apply_proc apply_draft;
    void *draft_user;
    xui_widget window,details,text,status,cancel,apply;
};

static void cancel(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_text_view *view=user;
    (void)xideDialogSetOpen(view->window,0);
}

static void apply(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_text_view *view=user;
    if (view->apply_draft) {
        if (view->apply_draft(xuiTextEditGetText(view->text),view->draft_user)==UID_OK)
            cancel(NULL,view);
        else (void)xuiLabelSetText(view->status,"无法应用文本修改。");
        return;
    }
    if (!uidAcceptResult(view->model,view->identity,view->revision)) {
        (void)xuiLabelSetText(view->status,"窗体已更新，请重新打开文本编辑器。");
        return;
    }
    uid_value text=uidString(xuiTextEditGetText(view->text));
    uid_change changes[UID_MAX_NODES];
    for (int i=0;i<view->count;++i)
        changes[i]=(uid_change){view->nodes[i],view->key,text};
    if (uidSetProperties(view->model,changes,view->count)!=UID_OK)
        (void)xuiLabelSetText(view->status,"该文本不符合所选属性的要求。");
    else cancel(NULL,view);
}

#define TRY(CALL) do { int result_=(CALL); if (result_) return result_; } while (0)
static int build(xide_form_text_view *view,xide_app *app)
{
    TRY(xideDialogCreate(app,&view->window,"编辑全文",600,410,14));
    TRY(xideDialogSetCancel(view->window,cancel,view));
    TRY(xideDialogFormBegin(view->window,394,278));
    const xui_label_desc_t label={.iSize=sizeof(label),.pFont=app->uiFont};
    TRY(xuiLabelCreate(app->context,&view->details,&label));
    TRY(xideDialogFormBlock(view->window,view->details,26,0));
    const xui_text_edit_desc_t text={.iSize=sizeof(text),.pFont=app->uiFont,.iMaxLength=UID_MAX_TEXT};
    TRY(xuiTextEditCreate(app->context,&view->text,&text));
    TRY(xideDialogFormBlock(view->window,view->text,260,1));
    TRY(xuiLabelCreate(app->context,&view->status,&label));
    TRY(xideDialogFormBlock(view->window,view->status,24,0));
    const xui_button_desc_t dismiss={.iSize=sizeof(dismiss),.pFont=app->uiFont,.sText="取消"};
    const xui_button_desc_t confirm={.iSize=sizeof(confirm),.pFont=app->uiFont,.sText="应用"};
    TRY(xuiButtonCreate(app->context,&view->cancel,&dismiss));
    TRY(xuiButtonCreate(app->context,&view->apply,&confirm));
    TRY(xuiButtonSetClick(view->cancel,cancel,view));
    TRY(xuiButtonSetClick(view->apply,apply,view));
    const xui_widget actions[]={view->cancel,view->apply};
    TRY(xideDialogFormActions(view->window,actions,2));
    return xideDialogFormEnd(view->window);
}

static int prepare(xide_form_text_view **owner,xide_app *app)
{
    if (xideFormTextViewIsOpen(*owner)) return UID_BUSY;
    xide_form_text_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        int result=build(view,app);
        if (result) { xideFormTextViewDestroy(view); return result; }
        *owner=view;
    }
    return UID_OK;
}

static int show(xide_form_text_view *view,xide_app *app,const char *title,const char *text,
                const char *details,xui_widget focus)
{
    TRY(xuiWindowSetTitle(view->window,title));
    TRY(xuiLabelSetText(view->details,details));
    TRY(xuiWidgetSetVisible(view->details,*details!=0));
    TRY(xuiLabelSetText(view->status,""));
    TRY(xuiWidgetSetAccessibleName(view->text,title));
    TRY(xuiTextEditSetText(view->text,text ? text : ""));
    TRY(xideDialogSetFocusRestore(view->window,focus));
    TRY(xideDialogSetOpen(view->window,1));
    int result=xuiSetFocusWidget(app->context,view->text);
    if (result) cancel(NULL,view);
    return result;
}

int xideFormTextViewOpen(xide_form_text_view **owner,xide_app *app,uid_document *model,
                         const uid_id *nodes,int count,const uid_property_desc *property,xui_widget focus)
{
    uid_value value;
    if (count<1 || count>UID_MAX_NODES || property->initial.kind!=UID_STRING ||
        uidGetProperty(model,nodes[0],property->id,&value)!=UID_OK) return UID_INVALID;
    TRY(prepare(owner,app));
    xide_form_text_view *view=*owner;
    view->model=model;
    view->apply_draft=NULL;
    view->count=count;
    memcpy(view->nodes,nodes,(size_t)count*sizeof(*nodes));
    view->key=property->id;
    view->identity=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    char details[256];
    if (count>1)
        snprintf(details,sizeof(details),"应用后将更新所选的 %d 个控件。当前显示首个控件的值。",count);
    else details[0]=0;
    return show(view,app,property->name,value.text,details,focus);
}

int xideFormTextViewOpenDraft(xide_form_text_view **owner,xide_app *app,const char *title,const char *text,
                              xui_widget focus,xide_form_text_apply_proc apply_draft,void *user)
{
    if (!apply_draft) return UID_INVALID;
    TRY(prepare(owner,app));
    xide_form_text_view *view=*owner;
    view->apply_draft=apply_draft;
    view->draft_user=user;
    return show(view,app,title,text,"",focus);
}
#undef TRY

int xideFormTextViewIsOpen(const xide_form_text_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormTextViewDestroy(xide_form_text_view *view)
{
    if (!view) return;
    const xui_widget widgets[]={view->details,view->text,view->status,view->cancel,view->apply};
    for (size_t i=0;i<sizeof(widgets)/sizeof(*widgets);++i)
        if (widgets[i] && !xuiWidgetGetParent(widgets[i])) (void)xuiWidgetDestroy(widgets[i]);
    xideDialogDestroy(view->window);
    free(view);
}
