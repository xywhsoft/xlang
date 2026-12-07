#include "ui/form_message_view.h"
#include "platform/path.h"
#include "services/ui_font.h"
#include "ui/dialog.h"
#include "ui/file_dialog.h"
#include "app_xrt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ADD, REMOVE, UP, DOWN, CHOOSE, CLEAR, BROWSE, PREVIEW, CANCEL, APPLY, ACTION_COUNT };
enum { SENDER, TIME, ID, BODY, TYPE, COLLAPSIBLE, COLLAPSED, SOURCE, FIELD_COUNT };

struct xide_form_message_view {
    xide_app *app;
    uid_document *model;
    uid_id node;
    uint64_t modelId,revision;
    char *directory,*initialMessages;
    int initialChoice;
    uid_messages messages;
    int part,editing,chosen,syncing,reveal;
    xui_file_dialog picker;
    xui_widget window,list,details,preview,status,fields[FIELD_COUNT],labels[TYPE+1],actions[ACTION_COUNT];
};

static void status(xide_form_message_view *view,const char *text)
{
    (void)xuiLabelSetText(view->status,text);
    xgeRenderRequest();
}

static int collect(xide_form_message_view *view)
{
    if (view->editing<0) return UID_OK;
    xui_message_node_t *row=&view->messages.rows[view->editing];
    const char *sender=xuiInputGetText(view->fields[SENDER]);
    const char *time=xuiInputGetText(view->fields[TIME]);
    const char *id=xuiInputGetText(view->fields[ID]);
    const char *body=xuiTextEditGetText(view->fields[BODY]);
    int type=xuiComboBoxGetSelected(view->fields[TYPE]);
    int collapsible=xuiCheckBoxGetChecked(view->fields[COLLAPSIBLE]);
    int collapsed=xuiCheckBoxGetChecked(view->fields[COLLAPSED]);
    if (!sender || !time || !id || !body || type<0) return UID_INVALID;
    if (strcmp(row->sId,id) || strcmp(row->sSender,sender) || strcmp(row->sTime,time) || strcmp(row->sText,body)) {
        int result=uidMessageRowSet(row,id,sender,time,body);
        if (result) return result;
    }
    row->iType=type;
    if (type==XUI_MESSAGE_NODE_AUXILIARY) {
        row->iFlags&=~(XUI_MESSAGE_NODE_FLAG_COLLAPSIBLE|XUI_MESSAGE_NODE_FLAG_COLLAPSED);
        if (collapsible) row->iFlags|=XUI_MESSAGE_NODE_FLAG_COLLAPSIBLE;
        if (collapsible && collapsed) row->iFlags|=XUI_MESSAGE_NODE_FLAG_COLLAPSED;
    }
    return UID_OK;
}

static void showFlags(xide_form_message_view *view)
{
    int aux=view->editing>=0 && xuiComboBoxGetSelected(view->fields[TYPE])==XUI_MESSAGE_NODE_AUXILIARY;
    (void)xuiWidgetSetEnabled(view->fields[COLLAPSIBLE],aux);
    (void)xuiWidgetSetEnabled(view->fields[COLLAPSED],aux && xuiCheckBoxGetChecked(view->fields[COLLAPSIBLE]));
}

static int previewRows(xide_form_message_view *view,int reveal)
{
    float scroll=xuiMessageListGetScroll(view->preview);
    int result=xuiMessageListSetNodes(view->preview,view->messages.rows,view->messages.count);
    if (!result) result=xuiMessageListSetSelected(view->preview,view->chosen);
    if (!result && scroll>0) result=xuiMessageListSetScroll(view->preview,scroll);
    if (!result && reveal && view->editing>=0) result=xuiMessageListEnsureVisible(view->preview,view->editing);
    return result;
}

static void refreshRows(xide_form_message_view *view,int reveal)
{
    const char *names[UID_MESSAGE_LIMIT];
    char labels[UID_MESSAGE_LIMIT][128];
    for (int i=0;i<view->messages.count;++i) {
        const xui_message_node_t *row=&view->messages.rows[i];
        const char *name=*row->sSender ? row->sSender : *row->sText ? row->sText : "（空白消息）";
        size_t length=strcspn(name,"\r\n");
        size_t bytes=length>86 ? 86 : length;
        while (bytes && ((unsigned char)name[bytes]&0xc0)==0x80) --bytes;
        snprintf(labels[i],sizeof(labels[i]),"%d  %s%.*s%s",i+1,
            i==view->chosen ? "✓ " : "",(int)bytes,name,name[bytes] ? "…" : "");
        names[i]=labels[i];
    }
    view->syncing=1;
    float scroll=xuiListViewGetScroll(view->list);
    int result=xuiListViewSetItems(view->list,names,view->messages.count);
    if (!result) result=xuiListViewSetSelected(view->list,view->editing);
    if (!result && scroll>0) result=xuiListViewSetScroll(view->list,scroll);
    if (!result && reveal && view->editing>=0) result=xuiListViewEnsureVisible(view->list,view->editing);
    const xui_message_node_t *row=view->editing>=0 ? &view->messages.rows[view->editing] : NULL;
    (void)xuiInputSetText(view->fields[SENDER],row ? row->sSender : "");
    (void)xuiInputSetText(view->fields[TIME],row ? row->sTime : "");
    (void)xuiInputSetText(view->fields[ID],row ? row->sId : "");
    (void)xuiTextEditSetText(view->fields[BODY],row ? row->sText : "");
    (void)xuiComboBoxSetSelected(view->fields[TYPE],row ? row->iType : XUI_MESSAGE_NODE_OTHER);
    (void)xuiCheckBoxSetChecked(view->fields[COLLAPSIBLE],row && (row->iFlags&XUI_MESSAGE_NODE_FLAG_COLLAPSIBLE));
    (void)xuiCheckBoxSetChecked(view->fields[COLLAPSED],row && (row->iFlags&XUI_MESSAGE_NODE_FLAG_COLLAPSED));
    for (int field=SENDER;field<=TYPE;++field) (void)xuiWidgetSetEnabled(view->fields[field],row!=NULL);
    showFlags(view);
    int enabled[]={view->messages.count<UID_MESSAGE_LIMIT,row!=NULL,view->editing>0,
        row && view->editing+1<view->messages.count,row && view->editing!=view->chosen,view->chosen>=0};
    for (int i=ADD;i<=CLEAR;++i) (void)xuiWidgetSetEnabled(view->actions[i],enabled[i]);
    if (!result) result=previewRows(view,reveal);
    view->syncing=0;
    status(view,result ? "无法刷新消息预览。" : "");
}

static void rowEdited(xide_form_message_view *view)
{
    if (view->syncing) return;
    showFlags(view);
    int result=collect(view);
    if (!result) result=previewRows(view,0);
    status(view,result ? "无法预览修改，请检查消息长度。" : "");
}

static void textChanged(xui_widget widget,const char *text,void *user)
{
    (void)widget;
    (void)text;
    rowEdited(user);
}

static void typeChanged(xui_widget widget,int index,int value,void *user)
{
    (void)widget;
    (void)index;
    (void)value;
    rowEdited(user);
}

static void flagChanged(xui_widget widget,int checked,void *user)
{
    (void)widget;
    (void)checked;
    rowEdited(user);
}

static void selectRow(xui_widget widget,int index,void *user)
{
    xide_form_message_view *view=user;
    if (view->syncing || index<0 || index>=view->messages.count || index==view->editing) return;
    if (collect(view)) {
        view->syncing=1;
        (void)xuiListViewSetSelected(widget,view->editing);
        view->syncing=0;
        status(view,"请缩短当前消息后再切换。");
        return;
    }
    view->editing=index;
    refreshRows(view,1);
}

static void previewEvent(xui_widget widget,const xui_message_list_event_t *event,void *user)
{
    (void)widget;
    xide_form_message_view *view=user;
    if (!view->syncing && event->iEvent==XUI_MESSAGE_EVENT_CLICK) selectRow(view->list,event->iIndex,view);
}

static const char *sourceValue(xide_form_message_view *view)
{
    return view->part==UID_MESSAGE_TEXT ? xuiTextEditGetText(view->fields[SOURCE]) : xuiInputGetText(view->fields[SOURCE]);
}

static int loadSource(xide_form_message_view *view)
{
    int result=xuiMessageListClear(view->preview);
    const char *text=sourceValue(view);
    if (result || !text || !*text) return result;
    xerror *previous=xrtTakeError();
    if (view->part==UID_MESSAGE_TEXT) result=xuiMessageListImportText(view->preview,text);
    else {
        char *path=xidePathResolve(view->directory,text);
        result=path ? uidMessageImportFile(view->preview,path) : XUI_ERROR_OUT_OF_MEMORY;
        free(path);
    }
    xrtErrorFree(xrtTakeError());
    xrtSetErrorTake(previous);
    return result;
}

static void previewSource(xide_form_message_view *view)
{
    int result=loadSource(view);
    if (result==XUI_ERROR_FILE_NOT_FOUND) status(view,"找不到消息文件。");
    else if (result) status(view,"无法读取消息记录，请检查来源内容。");
    else {
        int count=xuiMessageListGetNodeCount(view->preview);
        char text[64];
        snprintf(text,sizeof(text),"已读取 %d 条消息",count);
        status(view,text);
    }
}

static int sourceMessageAt(xui_widget preview,const uid_message_target *target)
{
    if (!target) return -1;
    const xui_message_node_t *row=xuiMessageListGetNode(preview,target->index);
    if (row && (!target->id || (row->sId && !strcmp(row->sId,target->id)))) return target->index;
    if (!target->id) return -1;
    int match=-1,count=xuiMessageListGetNodeCount(preview);
    for (int i=0;i<count;++i) {
        row=xuiMessageListGetNode(preview,i);
        if (!row || !row->sId || strcmp(row->sId,target->id)) continue;
        if (match>=0) return -1;
        match=i;
    }
    return match;
}

static void picked(xide_app *app,const char *path,void *user)
{
    (void)app;
    xide_form_message_view *view=user;
    view->picker=NULL;
    if (!path || !xideFormMessageViewIsOpen(view)) return;
    char *relative=xidePathRelative(view->directory,path);
    (void)xuiInputSetText(view->fields[SOURCE],relative ? relative : path);
    free(relative);
    previewSource(view);
}

static void apply(xide_form_message_view *view)
{
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        status(view,"窗体已更新，请重新打开消息表单。");
        return;
    }
    int result;
    if (view->part==UID_MESSAGE_ROWS) {
        char *json=NULL;
        result=uidMessagesWrite(&view->messages,&json);
        if (!result && (view->chosen!=view->initialChoice || strcmp(json,view->initialMessages))) {
            const uid_change changes[]={
                {view->node,"data.messages",uidArray(json)},{view->node,"data.selected",uidNumber(view->chosen)}
            };
            result=uidSetProperties(view->model,changes,2);
        }
        uidFree(json);
    } else {
        const char *text=sourceValue(view);
        if (!text || strlen(text)>UID_MAX_TEXT) { status(view,"消息来源过长。"); return; }
        result=loadSource(view);
        if (result && result!=XUI_ERROR_FILE_NOT_FOUND) { status(view,"无法读取消息记录，请检查来源内容。"); return; }
        result=uidSetProperty(view->model,view->node,uidMessageKeys[view->part],uidString(text));
    }
    if (result) status(view,"无法应用消息修改。");
    else (void)xideDialogSetOpen(view->window,0);
}

static void addRow(xide_form_message_view *view)
{
    char id[24];
    for (int n=1;;++n) {
        snprintf(id,sizeof(id),"m%d",n);
        int i=0;
        while (i<view->messages.count && strcmp(view->messages.rows[i].sId,id)) ++i;
        if (i==view->messages.count) break;
    }
    xui_message_node_t row={.iType=XUI_MESSAGE_NODE_OTHER};
    if (uidMessageRowSet(&row,id,"","","新消息")) { status(view,"无法添加消息。"); return; }
    view->editing=view->messages.count++;
    view->messages.rows[view->editing]=row;
    refreshRows(view,1);
    (void)xuiSetFocusWidget(view->app->context,view->fields[BODY]);
}

static void perform(xui_widget widget,void *user)
{
    xide_form_message_view *view=user;
    int action=0;
    while (action<ACTION_COUNT && widget!=view->actions[action]) ++action;
    if (action==ACTION_COUNT) return;
    if (action==CANCEL) { (void)xideDialogSetOpen(view->window,0); return; }
    if (action==PREVIEW) { previewSource(view); return; }
    if (action==BROWSE) {
        char *path=xidePathResolve(view->directory,sourceValue(view));
        if (xideFileDialogChoose(view->app,view->window,XUI_FILE_DIALOG_MODE_OPEN_FILE,"选择消息文件",
            "消息记录|*.txt;*.messages|所有文件|*.*",path ? path : view->directory,NULL,picked,view))
            view->picker=xideFileDialogCurrent(view->app);
        free(path);
        return;
    }
    if (action!=REMOVE && collect(view)) { status(view,"无法保存当前消息，请检查内容长度。"); return; }
    if (action==APPLY) { apply(view); return; }
    int index=view->editing;
    if (action==ADD && view->messages.count<UID_MESSAGE_LIMIT) { addRow(view); return; }
    if (action==REMOVE && index>=0) {
        uidMessageRowClear(&view->messages.rows[index]);
        --view->messages.count;
        memmove(view->messages.rows+index,view->messages.rows+index+1,
            (size_t)(view->messages.count-index)*sizeof(view->messages.rows[0]));
        if (view->chosen==index) view->chosen=-1;
        else if (view->chosen>index) --view->chosen;
        if (index>=view->messages.count) view->editing=view->messages.count-1;
    } else if ((action==UP || action==DOWN) && index>=0) {
        int next=index+(action==UP ? -1 : 1);
        if (next<0 || next>=view->messages.count) return;
        xui_message_node_t row=view->messages.rows[index];
        view->messages.rows[index]=view->messages.rows[next];
        view->messages.rows[next]=row;
        if (view->chosen==index) view->chosen=next;
        else if (view->chosen==next) view->chosen=index;
        view->editing=next;
    } else if (action==CHOOSE && index>=0) view->chosen=index;
    else if (action==CLEAR) view->chosen=-1;
    refreshRows(view,1);
}

#define TRY(call) do { int result=(call); if (result) return result; } while (0)

static int addField(xide_form_message_view *view,xui_widget widget,int height)
{
    TRY(xuiWidgetSetSizeMode(widget,XUI_SIZE_FILL,XUI_SIZE_FIXED));
    TRY(xuiWidgetSetPreferredSize(widget,(xui_vec2_t){0,xideUiHeight(view->app,height)}));
    return xuiWidgetAddChild(view->details,widget);
}

static int createText(xide_form_message_view *view,int field,const char *name,int multiline)
{
    if (multiline) {
        xui_text_edit_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont};
        TRY(xuiTextEditCreate(view->app->context,&view->fields[field],&desc));
        if (field!=SOURCE) TRY(xuiTextEditSetChange(view->fields[field],textChanged,view));
    } else {
        xui_input_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont};
        TRY(xuiInputCreate(view->app->context,&view->fields[field],&desc));
        if (field!=SOURCE) TRY(xuiInputSetChange(view->fields[field],textChanged,view));
    }
    return xuiWidgetSetAccessibleName(view->fields[field],name);
}

static int buildRows(xide_form_message_view *view)
{
    xui_context context=view->app->context;
    xui_font font=view->app->uiFont;
    TRY(xuiListViewCreate(context,&view->list,NULL));
    if (font) TRY(xuiListViewSetFont(view->list,font));
    TRY(xuiWidgetSetAccessibleName(view->list,"消息列表条目"));
    TRY(xuiListViewSetSelect(view->list,selectRow,view));
    TRY(xuiMessageListSetEvent(view->preview,previewEvent,view));
    TRY(xuiWidgetCreate(context,&view->details));
    TRY(xuiWidgetSetLayoutType(view->details,XUI_LAYOUT_COLUMN));
    const char *const titles[]={"发送者","时间","消息 ID","消息正文","消息类型"};
    for (int i=SENDER;i<=TYPE;++i) {
        xui_label_desc_t label={.iSize=sizeof(label),.pFont=font,.sText=titles[i]};
        TRY(xuiLabelCreate(context,&view->labels[i],&label));
        TRY(addField(view,view->labels[i],19));
        if (i==TYPE) {
            const char *types[]={"自己","对方","系统","附加消息"};
            xui_combobox_desc_t desc={.iSize=sizeof(desc),.pFont=font,.arrItems=types,.iItemCount=4};
            TRY(xuiComboBoxCreate(context,&view->fields[i],&desc));
            TRY(xuiWidgetSetAccessibleName(view->fields[i],titles[i]));
            TRY(xuiComboBoxSetSelect(view->fields[i],typeChanged,view));
        } else TRY(createText(view,i,titles[i],i==BODY));
        TRY(addField(view,view->fields[i],i==BODY ? 66 : 28));
    }
    const char *const flags[]={"允许折叠附加消息","初始折叠"};
    for (int i=COLLAPSIBLE;i<=COLLAPSED;++i) {
        xui_checkbox_desc_t desc={.iSize=sizeof(desc),.pFont=font,.sText=flags[i-COLLAPSIBLE],
            .fIndicatorSize=16,.fGap=8,.bUseBuiltinAtlas=1};
        TRY(xuiCheckBoxCreate(context,&view->fields[i],&desc));
        TRY(xuiCheckBoxSetChange(view->fields[i],flagChanged,view));
        TRY(addField(view,view->fields[i],25));
    }
    const xui_widget panes[]={view->list,view->details,view->preview};
    TRY(xideDialogFormRow(view->window,panes,3,340,1));
    TRY(xideDialogFormRow(view->window,view->actions,4,30,0));
    return xideDialogFormRow(view->window,view->actions+CHOOSE,2,30,0);
}

static int build(xide_form_message_view *view)
{
    int rows=view->part==UID_MESSAGE_ROWS;
    const char *title=rows ? "编辑消息列表" : view->part==UID_MESSAGE_TEXT ? "导入消息文本" : "选择消息文件";
    TRY(xideDialogCreate(view->app,&view->window,title,rows ? 940 : 680,rows ? 566 : 515,16));
    TRY(xideDialogFormBegin(view->window,rows ? 860 : 606,rows ? 515 : 454));
    xui_context context=view->app->context;
    xui_font font=view->app->uiFont;
    TRY(uidMessageCreate(context,font,&view->preview));
    TRY(xuiWidgetSetAccessibleName(view->preview,"消息气泡预览"));
    const char *const buttons[]={"添加消息","删除","上移","下移","设为初始消息","清除初始消息",
        "浏览文件","预览来源","取消","应用"};
    for (int i=0;i<ACTION_COUNT;++i) {
        if ((i<=CLEAR && !rows) || ((i==BROWSE || i==PREVIEW) && rows) ||
            (i==BROWSE && view->part!=UID_MESSAGE_FILE)) continue;
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=font,.sText=buttons[i]};
        TRY(xuiButtonCreate(context,&view->actions[i],&button));
        TRY(xuiButtonSetClick(view->actions[i],perform,view));
    }
    if (rows) TRY(buildRows(view));
    else {
        int multiline=view->part==UID_MESSAGE_TEXT;
        TRY(createText(view,SOURCE,multiline ? "XUI 消息记录文本" : "消息文件路径",multiline));
        if (multiline) TRY(xideDialogFormBlock(view->window,view->fields[SOURCE],143,0));
        else TRY(xideDialogFormField(view->window,"消息文件",view->fields[SOURCE],view->actions[BROWSE],NULL));
        TRY(xideDialogFormBlock(view->window,view->preview,222,1));
        TRY(xideDialogFormRow(view->window,view->actions+PREVIEW,1,30,0));
    }
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=font,.sText=""};
    TRY(xuiLabelCreate(context,&view->status,&label));
    TRY(xideDialogFormBlock(view->window,view->status,24,0));
    TRY(xideDialogFormActions(view->window,view->actions+CANCEL,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

int xideFormMessageViewOpen(xide_form_message_view **owner,xide_app *app,uid_document *model,
                           uid_id node,int part,const char *path,xui_widget focus,const uid_message_target *target)
{
    xide_form_message_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        view->part=part;
        view->editing=-1;
        if (build(view)!=XUI_OK) { xideFormMessageViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormMessageViewIsOpen(view)) return UID_BUSY;
    view->reveal=0;
    view->model=model;
    view->node=node;
    view->modelId=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    if (part==UID_MESSAGE_FILE) {
        char *directory=xidePathDirectory(path);
        if (!directory) return UID_ERROR;
        free(view->directory);
        view->directory=directory;
    }
    int result=uidMessageStyle(view->preview,model,node,1);
    if (result) return result;
    if (part==UID_MESSAGE_ROWS) {
        uidMessagesClear(&view->messages);
        result=uidMessagesGet(model,node,&view->messages);
        if (result) return result;
        uid_value selected;
        view->chosen=uidGetProperty(model,node,"data.selected",&selected)==UID_OK ? (int)selected.number : -1;
        if (view->chosen>=view->messages.count) view->chosen=-1;
        view->editing=view->chosen>=0 ? view->chosen : view->messages.count ? 0 : -1;
        if (target && target->index>=0 && target->index<view->messages.count) view->editing=target->index;
        refreshRows(view,0);
        uidFree(view->initialMessages);
        view->initialMessages=NULL;
        result=uidMessagesWrite(&view->messages,&view->initialMessages);
        if (result) return result;
        view->initialChoice=view->chosen;
        view->reveal=view->editing+1;
    } else {
        uid_value value;
        result=uidGetProperty(model,node,uidMessageKeys[part],&value);
        if (result) return result;
        result=part==UID_MESSAGE_TEXT ? xuiTextEditSetText(view->fields[SOURCE],value.text) :
            xuiInputSetText(view->fields[SOURCE],value.text);
        if (result) return result;
        previewSource(view);
        int index=sourceMessageAt(view->preview,target);
        if (index>=0) {
            (void)xuiMessageListSetSelected(view->preview,index);
            view->reveal=index+1;
        }
    }
    (void)xideDialogSetFocusRestore(view->window,focus);
    return xideDialogSetOpen(view->window,1);
}

int xideFormMessageViewIsOpen(const xide_form_message_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormMessageViewAfterLayout(xide_form_message_view *view)
{
    if (!xideFormMessageViewIsOpen(view) || !view->reveal) return;
    int index=view->reveal-1;
    view->reveal=0;
    if (view->list) (void)xuiListViewEnsureVisible(view->list,index);
    (void)xuiMessageListEnsureVisible(view->preview,index);
}

void xideFormMessageViewDestroy(xide_form_message_view *view)
{
    if (!view) return;
    if (view->picker && view->picker==xideFileDialogCurrent(view->app)) xideFileDialogDestroy(view->app);
    const xui_widget standalone[]={view->list,view->details,view->preview,view->status};
    for (int i=0;i<FIELD_COUNT;++i)
        if (view->fields[i] && !xuiWidgetGetParent(view->fields[i])) (void)xuiWidgetDestroy(view->fields[i]);
    for (int i=0;i<=TYPE;++i)
        if (view->labels[i] && !xuiWidgetGetParent(view->labels[i])) (void)xuiWidgetDestroy(view->labels[i]);
    for (int i=0;i<ACTION_COUNT;++i)
        if (view->actions[i] && !xuiWidgetGetParent(view->actions[i])) (void)xuiWidgetDestroy(view->actions[i]);
    for (size_t i=0;i<sizeof(standalone)/sizeof(*standalone);++i)
        if (standalone[i] && !xuiWidgetGetParent(standalone[i])) (void)xuiWidgetDestroy(standalone[i]);
    if (view->window) xideDialogDestroy(view->window);
    uidMessagesClear(&view->messages);
    uidFree(view->initialMessages);
    free(view->directory);
    free(view);
}
