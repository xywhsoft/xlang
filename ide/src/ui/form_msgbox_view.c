#include "ui/form_msgbox_view.h"
#include "ui/dialog.h"
#include "designer/uid/uid_msgbox.h"
#include "platform/path.h"
#include "app_xrt.h"
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ADD, REMOVE, UP, DOWN, CANCEL, APPLY, ACTIONS };
enum { MODE, LIST, CAPTION, RESULT, ROLE, MESSAGE, STATUS, PREVIEW, FIELDS };

struct xide_form_msgbox_view {
    xide_app *app;
    uid_document *model;
    uid_id node;
    uint64_t model_id, revision;
    uid_msgbox_buttons buttons;
    char *initialTitles,*initialRows;
    xui_msgbox preview;
    xui_surface icon;
    xui_widget window, fields[FIELDS], actions[ACTIONS];
    int mode, initialMode, selected, syncing, reveal;
};

static int custom(const xide_form_msgbox_view *view)
{
    return view->mode==XUI_MSGBOX_BUTTON_CUSTOM;
}

static void status(xide_form_msgbox_view *view,const char *message)
{
    (void)xuiLabelSetText(view->fields[STATUS],message);
    xgeRenderRequest();
}

static int collect(xide_form_msgbox_view *view)
{
    if (view->selected<0) return 1;
    const char *text=xuiInputGetText(view->fields[CAPTION]);
    int value=0, isCustom=custom(view);
    if (isCustom) {
        char *end;
        const char *number=xuiInputGetText(view->fields[RESULT]);
        errno=0;
        long parsed=strtol(number,&end,10);
        if (!*text || end==number || *end || errno==ERANGE || parsed<INT_MIN || parsed>INT_MAX) {
            status(view,"请输入按钮文字和有效的整数返回值。");
            return 0;
        }
        value=(int)parsed;
    }
    uid_msgbox_row *row=&view->buttons.rows[view->selected];
    char **target=isCustom ? &row->text : &view->buttons.titles[view->selected];
    if (strcmp(*target ? *target : "",text)) {
        char *copy=*text ? _strdup(text) : NULL;
        if (*text && !copy) { status(view,"无法暂存按钮文字。"); return 0; }
        free(*target);
        *target=copy;
    }
    if (isCustom) {
        row->result=value;
        row->semantic=xuiComboBoxGetSelected(view->fields[ROLE]);
    }
    return 1;
}

static void updateList(xide_form_msgbox_view *view)
{
    const char *names[XUI_MSGBOX_BUTTON_CAPACITY];
    int count=custom(view) ? view->buttons.count : UID_MSGBOX_TITLES;
    for (int i=0;i<count;++i)
        names[i]=custom(view) ? view->buttons.rows[i].text :
            view->buttons.titles[i] ? view->buttons.titles[i] : uidMsgBoxDefaultTitles[i];
    view->syncing=1;
    (void)xuiListViewSetItems(view->fields[LIST],names,count);
    (void)xuiListViewSetSelected(view->fields[LIST],view->selected);
    view->syncing=0;
}

static void refreshPreview(xide_form_msgbox_view *view)
{
    int result=uidMsgBoxApplyButtons(view->preview,view->mode,&view->buttons);
    if (!result) result=xuiMsgBoxSetMessage(view->preview,xuiTextEditGetText(view->fields[MESSAGE]));
    if (!result) result=uidMsgBoxPreviewButtons(view->preview);
    status(view,result ? "无法刷新对话框预览。" :
        custom(view) && !view->buttons.count ? "空列表会使用一个默认按钮。" :
        !custom(view) ? "清空文字可恢复预设名称。" : "");
}

static void showSelection(xide_form_msgbox_view *view)
{
    updateList(view);
    int index=view->selected, isCustom=custom(view), hasRow=index>=0;
    view->reveal=index+1;
    view->syncing=1;
    (void)xuiComboBoxSetSelected(view->fields[MODE],view->mode);
    (void)xuiWidgetSetEnabled(view->fields[CAPTION],hasRow);
    (void)xuiWidgetSetEnabled(view->fields[RESULT],isCustom && hasRow);
    (void)xuiWidgetSetEnabled(view->fields[ROLE],isCustom && hasRow);
    (void)xuiWidgetSetEnabled(view->actions[ADD],isCustom && view->buttons.count<XUI_MSGBOX_BUTTON_CAPACITY);
    (void)xuiWidgetSetEnabled(view->actions[REMOVE],isCustom && hasRow);
    (void)xuiWidgetSetEnabled(view->actions[UP],isCustom && index>0);
    (void)xuiWidgetSetEnabled(view->actions[DOWN],isCustom && hasRow && index+1<view->buttons.count);
    const char *caption=hasRow ? (isCustom ? view->buttons.rows[index].text : view->buttons.titles[index]) : NULL;
    (void)xuiInputSetText(view->fields[CAPTION],caption ? caption : "");
    char number[24]="";
    if (isCustom && hasRow) snprintf(number,sizeof(number),"%d",view->buttons.rows[index].result);
    (void)xuiInputSetText(view->fields[RESULT],number);
    (void)xuiComboBoxSetSelected(view->fields[ROLE],isCustom && hasRow ? view->buttons.rows[index].semantic : 0);
    view->syncing=0;
    refreshPreview(view);
}

static void selectRow(xui_widget widget,int index,void *user)
{
    (void)widget;
    xide_form_msgbox_view *view=user;
    int count=custom(view) ? view->buttons.count : UID_MSGBOX_TITLES;
    if (view->syncing || index<0 || index>=count || index==view->selected) return;
    if (collect(view)) {
        view->selected=index;
        showSelection(view);
    } else updateList(view);
}

static void changeMode(xui_widget widget,int item,int value,void *user)
{
    (void)item;
    xide_form_msgbox_view *view=user;
    if (view->syncing || view->mode==value) return;
    if (!collect(view)) {
        view->syncing=1;
        (void)xuiComboBoxSetSelected(widget,view->mode);
        view->syncing=0;
        return;
    }
    view->mode=value;
    view->selected=custom(view) ? (view->buttons.count ? 0 : -1) :
        value>=XUI_MSGBOX_BUTTON_YES_NO ? XUI_MSGBOX_BUTTON_TITLE_YES-1 : 0;
    showSelection(view);
}

static void changed(xui_widget widget,const char *text,void *user)
{
    (void)text;
    xide_form_msgbox_view *view=user;
    if (view->syncing) return;
    if (widget==view->fields[MESSAGE] || collect(view)) {
        if (widget==view->fields[CAPTION]) updateList(view);
        refreshPreview(view);
    }
}

static void changeRole(xui_widget widget,int item,int value,void *user)
{
    (void)item;
    (void)value;
    changed(widget,NULL,user);
}

static int previewClick(xui_widget widget,const xui_event_t *event,void *user)
{
    (void)widget;
    if (event->iButton!=XUI_POINTER_BUTTON_LEFT) return XUI_OK;
    xide_form_msgbox_view *view=user;
    int button=uidMsgBoxHit(view->preview,event->fX,event->fY);
    if (button<0) return XUI_OK;
    selectRow(view->fields[LIST],uidMsgBoxButtonRow(view->mode,button),view);
    return XUI_EVENT_DISPATCH_STOP;
}

static void apply(xide_form_msgbox_view *view)
{
    if (!uidAcceptResult(view->model,view->model_id,view->revision)) {
        status(view,"窗体已更新，请重新打开对话框属性。");
        return;
    }
    char *titles=NULL,*rows=NULL;
    int result=uidMsgBoxPartWrite(&view->buttons,0,&titles);
    if (!result) result=uidMsgBoxPartWrite(&view->buttons,1,&rows);
    uid_value mode,message;
    if (!result) result=uidGetProperty(view->model,view->node,"behavior.buttons",&mode);
    if (!result) result=uidGetProperty(view->model,view->node,"text.message",&message);
    if (!result) {
        uid_change changes[4];
        int count=0;
        if (strcmp(titles,view->initialTitles))
            changes[count++]=(uid_change){view->node,uidMsgBoxKeys[0],uidArray(titles)};
        if (strcmp(rows,view->initialRows))
            changes[count++]=(uid_change){view->node,uidMsgBoxKeys[1],uidArray(rows)};
        /* A button-property shortcut can preview a different mode without changing the form. */
        if ((count || view->mode!=view->initialMode) && view->mode!=(int)mode.number)
            changes[count++]=(uid_change){view->node,"behavior.buttons",uidNumber(view->mode)};
        const char *text=xuiTextEditGetText(view->fields[MESSAGE]);
        if (strcmp(text,message.text))
            changes[count++]=(uid_change){view->node,"text.message",uidString(text)};
        if (count) result=uidSetProperties(view->model,changes,count);
    }
    uidFree(titles);
    uidFree(rows);
    if (!result) (void)xideDialogSetOpen(view->window,0);
    else status(view,"无法应用对话框属性。");
}

static void action(xui_widget widget,void *user)
{
    xide_form_msgbox_view *view=user;
    if (widget==view->actions[CANCEL]) { (void)xideDialogSetOpen(view->window,0); return; }
    int index=view->selected;
    if (widget==view->actions[REMOVE] && custom(view) && index>=0) {
        free(view->buttons.rows[index].text);
        --view->buttons.count;
        memmove(view->buttons.rows+index,view->buttons.rows+index+1,
            (size_t)(view->buttons.count-index)*sizeof(view->buttons.rows[0]));
        if (index>=view->buttons.count) view->selected=view->buttons.count-1;
    } else {
        if (!collect(view)) return;
        if (widget==view->actions[APPLY]) { apply(view); return; }
        if (!custom(view)) return;
        if (widget==view->actions[ADD] && view->buttons.count<XUI_MSGBOX_BUTTON_CAPACITY) {
            char *caption=_strdup("新按钮");
            if (!caption) { status(view,"无法添加按钮。"); return; }
            index=view->buttons.count++;
            view->buttons.rows[index]=(uid_msgbox_row){caption,index,XUI_BUTTON_SEMANTIC_DEFAULT};
            view->selected=index;
        } else if (index>=0) {
            int next=index+(widget==view->actions[UP] ? -1 : 1);
            if (next<0 || next>=view->buttons.count) return;
            uid_msgbox_row row=view->buttons.rows[index];
            view->buttons.rows[index]=view->buttons.rows[next];
            view->buttons.rows[next]=row;
            view->selected=next;
        }
    }
    showSelection(view);
}

#define TRY(call) do { int result_=(call); if (result_!=XUI_OK) return result_; } while (0)
static int build(xide_form_msgbox_view *view)
{
    xui_context context=view->app->context;
    xui_font font=view->app->uiFont;
    xui_widget *w=view->fields;
    TRY(xideDialogCreate(view->app,&view->window,"MsgBox 消息框",748,730,14));
    TRY(xideDialogFormBegin(view->window,680,654));
    TRY(xuiWidgetCreate(context,&w[PREVIEW]));
    TRY(xuiWidgetSetAccessibleName(w[PREVIEW],"消息框预览"));
    TRY(xuiWidgetSetOverflow(w[PREVIEW],XUI_OVERFLOW_HIDDEN));
    TRY(xuiWidgetSetEventHandler(w[PREVIEW],XUI_EVENT_POINTER_DOWN,previewClick,view));
    TRY(xideDialogFormBlock(view->window,w[PREVIEW],192,1));

    static const char *modes[]={"确定","确定 / 取消","是 / 否","是 / 否 / 取消","自定义"};
    static const char *semantics[]={"普通","主要","危险"};
    const xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=font};
    TRY(xuiComboBoxCreate(context,&w[MODE],&combo));
    TRY(xuiComboBoxSetItems(w[MODE],modes,5));
    TRY(xuiWidgetSetAccessibleName(w[MODE],"按钮组合"));
    TRY(xuiComboBoxSetSelect(w[MODE],changeMode,view));
    TRY(xideDialogFormField(view->window,"按钮组合",w[MODE],NULL,NULL));

    const xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=font,.fItemHeight=24};
    TRY(xuiListViewCreate(context,&w[LIST],&list));
    TRY(xuiWidgetSetAccessibleName(w[LIST],"按钮顺序"));
    TRY(xuiListViewSetSelect(w[LIST],selectRow,view));
    TRY(xideDialogFormBlock(view->window,w[LIST],92,1));
    const char *verbs[]={"添加按钮","删除按钮","上移","下移","取消","应用"};
    for (int i=0;i<ACTIONS;++i) {
        const xui_button_desc_t button={.iSize=sizeof(button),.pFont=font,.sText=verbs[i]};
        TRY(xuiButtonCreate(context,&view->actions[i],&button));
        TRY(xuiButtonSetClick(view->actions[i],action,view));
    }
    TRY(xideDialogFormRow(view->window,view->actions,4,28,0));
    const char *names[]={"按钮文字","返回值"};
    for (int i=0;i<2;++i) {
        const xui_input_desc_t input={.iSize=sizeof(input),.pFont=font,.iMaxLength=UID_MAX_TEXT};
        TRY(xuiInputCreate(context,&w[CAPTION+i],&input));
        TRY(xuiWidgetSetAccessibleName(w[CAPTION+i],names[i]));
        TRY(xuiInputSetChange(w[CAPTION+i],changed,view));
        TRY(xideDialogFormField(view->window,names[i],w[CAPTION+i],NULL,NULL));
    }
    TRY(xuiComboBoxCreate(context,&w[ROLE],&combo));
    TRY(xuiComboBoxSetItems(w[ROLE],semantics,3));
    TRY(xuiWidgetSetAccessibleName(w[ROLE],"按钮语义"));
    TRY(xuiComboBoxSetSelect(w[ROLE],changeRole,view));
    TRY(xideDialogFormField(view->window,"按钮语义",w[ROLE],NULL,NULL));
    const xui_text_edit_desc_t message={.iSize=sizeof(message),.pFont=font,.sPlaceholder="对话框正文",
        .bWordWrap=1,.iMaxLength=UID_MAX_TEXT};
    TRY(xuiTextEditCreate(context,&w[MESSAGE],&message));
    TRY(xuiWidgetSetAccessibleName(w[MESSAGE],"对话框正文"));
    TRY(xuiTextEditSetChange(w[MESSAGE],changed,view));
    TRY(xideDialogFormBlock(view->window,w[MESSAGE],70,1));
    const xui_label_desc_t label={.iSize=sizeof(label),.pFont=font,.sText=""};
    TRY(xuiLabelCreate(context,&w[STATUS],&label));
    TRY(xideDialogFormBlock(view->window,w[STATUS],22,0));
    TRY(xideDialogFormActions(view->window,view->actions+CANCEL,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

static void destroyPreview(xide_form_msgbox_view *view)
{
    if (!view->preview) return;
    (void)xuiWidgetSetCacheRenderCallback(view->fields[PREVIEW],NULL,NULL);
    (void)xuiWidgetSetLayoutChildrenCallback(view->fields[PREVIEW],NULL,NULL);
    xuiMsgBoxDestroy(view->preview);
    view->preview=NULL;
    if (view->icon) view->app->proxy.surfaceDestroy(&view->app->proxy,view->icon);
    view->icon=NULL;
}

static int loadIcon(xide_form_msgbox_view *view,uid_document *model,uid_id node,const char *formPath)
{
    xui_proxy_t *proxy=&view->app->proxy;
    uid_value source;
    if (uidGetProperty(model,node,"data.iconSource",&source)!=UID_OK ||
        !*source.text || !proxy->surfaceLoadFile || !proxy->surfaceDestroy) return UID_OK;
    char *directory=xidePathDirectory(formPath);
    char *path=directory ? xidePathResolve(directory,source.text) : NULL;
    if (path) {
        xerror *previous=xrtTakeError();
        (void)proxy->surfaceLoadFile(proxy,&view->icon,path,XUI_SURFACE_ALPHA_PREMULTIPLIED);
        xrtErrorFree(xrtTakeError());
        xrtSetErrorTake(previous);
    }
    free(directory);
    free(path);
    return view->icon ? uidMsgBoxSetIcon(view->preview,model,node,view->icon) : UID_OK;
}

int xideFormMsgBoxViewOpen(xide_form_msgbox_view **owner,xide_app *app,uid_document *model,
                          uid_id node,int requested,int target,const char *formPath,xui_widget focus)
{
    xide_form_msgbox_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        if (build(view)!=XUI_OK) { xideFormMsgBoxViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormMsgBoxViewIsOpen(view)) return UID_BUSY;
    destroyPreview(view);
    uidMsgBoxButtonsClear(&view->buttons);
    uidFree(view->initialTitles);
    uidFree(view->initialRows);
    view->initialTitles=view->initialRows=NULL;
    uid_value mode,message;
    if (uidGetProperty(model,node,"behavior.buttons",&mode) || uidGetProperty(model,node,"text.message",&message))
        return UID_INVALID;
    int result=uidMsgBoxButtonsGet(model,node,&view->buttons);
    if (!result) result=uidMsgBoxPartWrite(&view->buttons,0,&view->initialTitles);
    if (!result) result=uidMsgBoxPartWrite(&view->buttons,1,&view->initialRows);
    if (!result) result=uidMsgBoxCreate(model,node,app->context,app->uiFont,0.86f,&view->preview);
    if (!result) result=loadIcon(view,model,node,formPath);
    if (!result) result=uidMsgBoxEmbed(view->preview,view->fields[PREVIEW]);
    if (result) { destroyPreview(view); return result; }
    view->model=model;
    view->node=node;
    view->model_id=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    view->mode=(int)mode.number;
    if (requested==1) view->mode=XUI_MSGBOX_BUTTON_CUSTOM;
    else if (requested==0 && custom(view)) view->mode=XUI_MSGBOX_BUTTON_OK_CANCEL;
    view->initialMode=view->mode;
    int row=target>=0 ? uidMsgBoxButtonRow(view->mode,target) : -1;
    if (custom(view)) view->selected=row>=0 && row<view->buttons.count ? row : view->buttons.count ? 0 : -1;
    else view->selected=row>=0 ? row : uidMsgBoxButtonRow(view->mode,0);
    view->syncing=1;
    (void)xuiTextEditSetText(view->fields[MESSAGE],message.text);
    view->syncing=0;
    showSelection(view);
    (void)xideDialogSetFocusRestore(view->window,focus);
    if (xideDialogSetOpen(view->window,1)!=XUI_OK) return UID_ERROR;
    if (target==UID_MSGBOX_HIT_MESSAGE) (void)xuiSetFocusWidget(app->context,view->fields[MESSAGE]);
    return UID_OK;
}

int xideFormMsgBoxViewIsOpen(const xide_form_msgbox_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormMsgBoxViewAfterLayout(xide_form_msgbox_view *view)
{
    if (!xideFormMsgBoxViewIsOpen(view) || !view->reveal) return;
    (void)xuiListViewEnsureVisible(view->fields[LIST],view->reveal-1);
    view->reveal=0;
}

void xideFormMsgBoxViewDestroy(xide_form_msgbox_view *view)
{
    if (!view) return;
    destroyPreview(view);
    for (int i=0;i<FIELDS;++i)
        if (view->fields[i] && !xuiWidgetGetParent(view->fields[i])) (void)xuiWidgetDestroy(view->fields[i]);
    for (int i=0;i<ACTIONS;++i)
        if (view->actions[i] && !xuiWidgetGetParent(view->actions[i])) (void)xuiWidgetDestroy(view->actions[i]);
    if (view->window) xideDialogDestroy(view->window);
    uidMsgBoxButtonsClear(&view->buttons);
    uidFree(view->initialTitles);
    uidFree(view->initialRows);
    free(view);
}
