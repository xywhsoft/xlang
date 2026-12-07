#include "ui/form_combo_view.h"
#include "ui/dialog.h"
#include "designer/uid/uid_combo.h"
#include "services/ui_font.h"
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ADD, REMOVE, UP, DOWN, CHOOSE, CLEAR, CANCEL, APPLY, ACTION_COUNT };
enum { LABEL, VALUE, ICON, ENABLED, SEPARATOR, BY_VALUE, FIELD_COUNT };

struct xide_form_combo_view {
    xide_app *app;
    uid_document *model;
    uid_id node;
    uint64_t modelId,revision;
    uid_combo_items items;
    char *initialItems;
    int initialChoice, initialByValue, initialPending;
    int initialIndex, initialValue;
    int editing,chosen,pending,syncing;
    xui_widget window,list,preview,status,details,fields[FIELD_COUNT],captions[3],actions[ACTION_COUNT];
};

static void showStatus(xide_form_combo_view *view,const char *message)
{
    (void)xuiLabelSetText(view->status,message);
    xgeRenderRequest();
}

static int draftChoice(const xide_form_combo_view *view)
{
    if (!view->pending) return uidComboSelectable(&view->items,view->chosen) ? view->chosen : -1;
    if (xuiCheckBoxGetChecked(view->fields[BY_VALUE])) return uidComboIndexForValue(&view->items,view->initialValue);
    return uidComboSelectable(&view->items,view->initialIndex) ? view->initialIndex : -1;
}

static void showDraftStatus(xide_form_combo_view *view,const char *message)
{
    if (*message || (!view->pending && view->chosen<0) || draftChoice(view)>=0) {
        showStatus(view,message);
        return;
    }
    char status[96];
    int index=view->chosen>=0 ? view->chosen : view->initialIndex;
    int value=view->chosen>=0 ? view->items.items[view->chosen].iValue : view->initialValue;
    if (xuiCheckBoxGetChecked(view->fields[BY_VALUE]))
        snprintf(status,sizeof(status),"等待值为 %d 的可选项。",value);
    else if (index>=0)
        snprintf(status,sizeof(status),"等待索引为 %d 的可选项。",index);
    else status[0]='\0';
    showStatus(view,status);
}

static int readInteger(xui_widget input,int *out)
{
    const char *text=xuiInputGetText(input);
    if (!text) return 0;
    char *end;
    errno=0;
    long value=strtol(text,&end,10);
    if (end==text || *end || errno || value<INT_MIN || value>INT_MAX) return 0;
    *out=(int)value;
    return 1;
}

static int collect(xide_form_combo_view *view)
{
    if (view->editing<0) return 1;
    xui_combobox_item_t *item=&view->items.items[view->editing];
    int value,icon;
    if (!readInteger(view->fields[VALUE],&value) || !readInteger(view->fields[ICON],&icon)) {
        showStatus(view,"选项值和图标编号需要是 32 位整数。");
        return 0;
    }
    const char *text=xuiTextEditGetText(view->fields[LABEL]);
    if (!text || strlen(text)>UID_MAX_TEXT) {
        showStatus(view,"选项文字过长，请缩短后重试。");
        return 0;
    }
    if (strcmp(item->sText,text)) {
        char *copy=_strdup(text);
        if (!copy) { showStatus(view,"无法保存选项文字。"); return 0; }
        free((char*)item->sText);
        item->sText=copy;
    }
    item->iValue=value;
    item->iIcon=icon;
    item->bEnabled=xuiCheckBoxGetChecked(view->fields[ENABLED]);
    item->bSeparator=xuiCheckBoxGetChecked(view->fields[SEPARATOR]);
    return 1;
}

static int refreshPreview(xide_form_combo_view *view)
{
    int choice=draftChoice(view);
    const char *labels[XUI_COMBOBOX_ITEM_CAPACITY];
    char lines[XUI_COMBOBOX_ITEM_CAPACITY][144];
    for (int i=0;i<view->items.count;++i) {
        const xui_combobox_item_t *item=&view->items.items[i];
        const char *text=*item->sText ? item->sText : "（空白）";
        size_t length=strcspn(text,"\r\n");
        size_t bytes=length<108 ? length : 108;
        while (bytes && ((unsigned char)text[bytes]&0xc0)==0x80) --bytes;
        if (item->bSeparator) snprintf(lines[i],sizeof(lines[i]),"────────  分隔线");
        else snprintf(lines[i],sizeof(lines[i]),"%s%.*s%s",
            i==choice ? "初始  " : item->bEnabled ? "" : "禁用  ",(int)bytes,text,text[bytes] ? "…" : "");
        labels[i]=lines[i];
    }
    view->syncing=1;
    float scroll=xuiListViewGetScroll(view->list);
    int result=xuiListViewSetItems(view->list,labels,view->items.count);
    if (!result) result=xuiListViewSetSelected(view->list,view->editing);
    if (!result) result=xuiListViewSetScroll(view->list,scroll);
    if (!result) result=xuiComboBoxSetItemData(view->preview,view->items.items,view->items.count);
    if (!result) result=xuiComboBoxSetSelected(view->preview,choice);
    int editing=view->editing>=0;
    const int available[]={view->items.count<XUI_COMBOBOX_ITEM_CAPACITY,editing,view->editing>0,
        editing && view->editing+1<view->items.count,uidComboSelectable(&view->items,view->editing),
        view->chosen>=0 || view->pending};
    for (int i=0;i<CANCEL;++i) (void)xuiWidgetSetEnabled(view->actions[i],available[i]);
    view->syncing=0;
    xgeRenderRequest();
    return result;
}

static int render(xide_form_combo_view *view)
{
    view->syncing=1;
    int editing=view->editing>=0;
    const xui_combobox_item_t empty={.sText=""};
    const xui_combobox_item_t *item=editing ? &view->items.items[view->editing] : &empty;
    char value[32],icon[32];
    snprintf(value,sizeof(value),"%d",item->iValue);
    snprintf(icon,sizeof(icon),"%d",item->iIcon);
    (void)xuiTextEditSetText(view->fields[LABEL],item->sText);
    (void)xuiInputSetText(view->fields[VALUE],editing ? value : "");
    (void)xuiInputSetText(view->fields[ICON],editing ? icon : "");
    (void)xuiCheckBoxSetChecked(view->fields[ENABLED],item->bEnabled);
    (void)xuiCheckBoxSetChecked(view->fields[SEPARATOR],item->bSeparator);
    for (int field=LABEL;field<BY_VALUE;++field) (void)xuiWidgetSetEnabled(view->fields[field],editing);
    view->syncing=0;
    return refreshPreview(view);
}

static void selectRow(xui_widget widget,int index,void *user)
{
    xide_form_combo_view *view=user;
    if (view->syncing || index<0 || index>=view->items.count || index==view->editing) return;
    if (!collect(view)) {
        view->syncing=1;
        (void)xuiListViewSetSelected(widget,view->editing);
        view->syncing=0;
        return;
    }
    view->editing=index;
    showDraftStatus(view,render(view) ? "无法刷新选项。" : "");
}

static void choosePreview(xui_widget widget,int index,int value,void *user)
{
    (void)widget;
    (void)value;
    xide_form_combo_view *view=user;
    if (view->syncing || !xideFormComboViewIsOpen(view)) return;
    if (!collect(view)) {
        (void)xuiComboBoxSetSelected(view->preview,draftChoice(view));
        return;
    }
    view->pending=0;
    view->chosen=uidComboSelectable(&view->items,index) ? index : -1;
    if (view->chosen>=0) view->editing=view->chosen;
    showDraftStatus(view,render(view) ? "无法刷新初始选项。" : "");
}

static void apply(xide_form_combo_view *view)
{
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        showStatus(view,"窗体已更新，请重新打开下拉选项表单。");
        return;
    }
    int byValue=xuiCheckBoxGetChecked(view->fields[BY_VALUE]);
    int chosenValue=view->chosen>=0 ? view->items.items[view->chosen].iValue : view->initialValue;
    int matching=byValue && view->chosen>=0 ? uidComboIndexForValue(&view->items,chosenValue) : -1;
    if (matching>=0 && matching!=view->chosen) {
        showStatus(view,"初始选项值与上方选项重复。请改用唯一的值，或取消按值选择。");
        return;
    }
    char *json=NULL;
    int result=uidComboItemsWrite(&view->items,&json);
    int selectionChanged=view->chosen!=view->initialChoice || view->pending!=view->initialPending;
    if (!result && (selectionChanged || byValue!=view->initialByValue ||
                    strcmp(json,view->initialItems))) {
        const uid_change changes[]={
            {view->node,"data.items",uidArray(json)},{view->node,"behavior.useValue",uidBool(byValue)},
            {view->node,"data.selected",uidNumber(view->chosen)},{view->node,"data.selectedValue",uidNumber(chosenValue)},
            {view->node,"data.noSelection",uidBool(view->chosen<0)}
        };
        int count=view->chosen>=0 || selectionChanged ? (int)(sizeof(changes)/sizeof(*changes)) : 2;
        result=uidSetProperties(view->model,changes,count);
    }
    uidFree(json);
    if (!result) (void)xideDialogSetOpen(view->window,0);
    else showStatus(view,"无法保存下拉选项。");
}

static void perform(xui_widget widget,void *user)
{
    xide_form_combo_view *view=user;
    int action=0;
    while (action<ACTION_COUNT && widget!=view->actions[action]) ++action;
    if (action==ACTION_COUNT) return;
    if (action==CANCEL) { (void)xideDialogSetOpen(view->window,0); return; }
    if (!collect(view)) return;
    if (action==APPLY) { apply(view); return; }
    int index=view->editing;
    if (action==ADD && view->items.count<XUI_COMBOBOX_ITEM_CAPACITY) {
        char *text=_strdup("新选项");
        if (!text) { showStatus(view,"无法添加选项。"); return; }
        int value=view->items.count+1;
        for (int i=0;i<view->items.count;++i) {
            if (view->items.items[i].iValue!=value) continue;
            ++value;
            i=-1;
        }
        view->editing=view->items.count++;
        view->items.items[view->editing]=(xui_combobox_item_t){.sText=text,.iValue=value,.bEnabled=1};
    } else if (action==REMOVE && index>=0) {
        free((char*)view->items.items[index].sText);
        memmove(view->items.items+index,view->items.items+index+1,
            (size_t)(--view->items.count-index)*sizeof(view->items.items[0]));
        if (view->chosen==index) view->chosen=-1;
        else if (view->chosen>index) --view->chosen;
        if (view->editing>=view->items.count) view->editing=view->items.count-1;
    } else if ((action==UP || action==DOWN) && index>=0) {
        int next=index+(action==UP ? -1 : 1);
        if (next<0 || next>=view->items.count) return;
        xui_combobox_item_t moved=view->items.items[index];
        view->items.items[index]=view->items.items[next];
        view->items.items[next]=moved;
        if (view->chosen==index) view->chosen=next;
        else if (view->chosen==next) view->chosen=index;
        view->editing=next;
    } else if (action==CHOOSE && uidComboSelectable(&view->items,index)) {
        view->chosen=index;
        view->pending=0;
    } else if (action==CLEAR) {
        view->chosen=-1;
        view->pending=0;
    }
    showDraftStatus(view,render(view) ? "无法刷新选项。" : "");
    if (action==ADD && view->editing>=0) (void)xuiSetFocusWidget(view->app->context,view->fields[LABEL]);
}

static void refreshDraft(xide_form_combo_view *view)
{
    if (view->syncing || !collect(view)) return;
    showDraftStatus(view,refreshPreview(view) ? "无法刷新选项。" : "");
}

static void editText(xui_widget widget,const char *text,void *user)
{
    (void)widget;
    (void)text;
    refreshDraft(user);
}

static void editFlags(xui_widget widget,int checked,void *user)
{
    (void)widget;
    (void)checked;
    refreshDraft(user);
}

#define TRY(call) do { int xuiResult=(call); if (xuiResult) return xuiResult; } while (0)
static int build(xide_form_combo_view *view)
{
    xide_app *app=view->app;
    xui_context context=app->context;
    TRY(xideDialogCreate(app,&view->window,"编辑下拉选项",820,532,16));
    TRY(xideDialogFormBegin(view->window,728,470));
    TRY(uidComboCreate(context,app->uiFont,&view->preview));
    TRY(xuiWidgetSetAccessibleName(view->preview,"下拉选项预览"));
    TRY(xuiComboBoxSetSelect(view->preview,choosePreview,view));
    TRY(xideDialogFormField(view->window,"试选初始选项",view->preview,NULL,NULL));
    TRY(xuiListViewCreate(context,&view->list,NULL));
    if (app->uiFont) TRY(xuiListViewSetFont(view->list,app->uiFont));
    TRY(xuiWidgetSetAccessibleName(view->list,"下拉选项列表"));
    TRY(xuiListViewSetSelect(view->list,selectRow,view));
    TRY(xuiWidgetCreate(context,&view->details));
    TRY(xuiWidgetSetLayoutType(view->details,XUI_LAYOUT_COLUMN));
    const char *const titles[]={"选项文字","选项值","图标编号（0 表示无图标）"};
    for (int i=0;i<3;++i) {
        xui_label_desc_t label={.iSize=sizeof(label),.pFont=app->uiFont,.sText=titles[i]};
        TRY(xuiLabelCreate(context,&view->captions[i],&label));
        if (i==0) {
            xui_text_edit_desc_t text={.iSize=sizeof(text),.pFont=app->uiFont};
            TRY(xuiTextEditCreate(context,&view->fields[i],&text));
            TRY(xuiTextEditSetChange(view->fields[i],editText,view));
        } else {
            xui_input_desc_t input={.iSize=sizeof(input),.pFont=app->uiFont};
            TRY(xuiInputCreate(context,&view->fields[i],&input));
            TRY(xuiInputSetChange(view->fields[i],editText,view));
        }
        TRY(xuiWidgetSetAccessibleName(view->fields[i],titles[i]));
        const xui_widget widgets[]={view->captions[i],view->fields[i]};
        for (int slot=0;slot<2;++slot) {
            int height=slot ? (i==0 ? 54 : 28) : 21;
            TRY(xuiWidgetSetSizeMode(widgets[slot],XUI_SIZE_FILL,XUI_SIZE_FIXED));
            TRY(xuiWidgetSetPreferredSize(widgets[slot],(xui_vec2_t){0,xideUiHeight(app,height)}));
            TRY(xuiWidgetAddChild(view->details,widgets[slot]));
        }
    }
    const char *const flags[]={"启用选项","分隔线","按选项值选中"};
    for (int i=ENABLED;i<FIELD_COUNT;++i) {
        xui_checkbox_desc_t check={.iSize=sizeof(check),.pFont=app->uiFont,.sText=flags[i-ENABLED],
            .fIndicatorSize=16,.fGap=8,.bUseBuiltinAtlas=1};
        TRY(xuiCheckBoxCreate(context,&view->fields[i],&check));
        TRY(xuiWidgetSetAccessibleName(view->fields[i],check.sText));
        TRY(xuiCheckBoxSetChange(view->fields[i],editFlags,view));
        TRY(xuiWidgetSetSizeMode(view->fields[i],XUI_SIZE_FILL,XUI_SIZE_FIXED));
        TRY(xuiWidgetSetPreferredSize(view->fields[i],(xui_vec2_t){0,xideUiHeight(app,26)}));
        TRY(xuiWidgetAddChild(view->details,view->fields[i]));
    }
    xui_widget panes[]={view->list,view->details};
    TRY(xideDialogFormRow(view->window,panes,2,256,1));
    const char *const captions[]={"添加选项","删除","上移","下移","设为初始选项","清空初始选项","取消","应用"};
    for (int i=0;i<ACTION_COUNT;++i) {
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=app->uiFont,.sText=captions[i]};
        TRY(xuiButtonCreate(context,&view->actions[i],&button));
        TRY(xuiButtonSetClick(view->actions[i],perform,view));
    }
    TRY(xideDialogFormRow(view->window,view->actions,4,30,0));
    TRY(xideDialogFormRow(view->window,view->actions+CHOOSE,2,30,0));
    xui_label_desc_t status={.iSize=sizeof(status),.pFont=app->uiFont,.sText=""};
    TRY(xuiLabelCreate(context,&view->status,&status));
    TRY(xideDialogFormBlock(view->window,view->status,24,0));
    TRY(xideDialogFormActions(view->window,view->actions+CANCEL,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

int xideFormComboViewOpen(xide_form_combo_view **owner,xide_app *app,uid_document *model,uid_id node,xui_widget focus)
{
    xide_form_combo_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        if (build(view)!=XUI_OK) { xideFormComboViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormComboViewIsOpen(view)) return UID_BUSY;
    uidComboItemsClear(&view->items);
    int result=uidComboItemsGet(model,node,&view->items);
    if (result) return result;
    view->model=model;
    view->node=node;
    view->modelId=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    view->chosen=uidComboInitial(model,node,&view->items);
    view->editing=view->chosen>=0 ? view->chosen : view->items.count ? 0 : -1;
    uid_value value;
    int byValue=uidGetProperty(model,node,"behavior.useValue",&value)==UID_OK && value.number!=0;
    int cleared=uidGetProperty(model,node,"data.noSelection",&value)==UID_OK && value.number!=0;
    view->initialIndex=uidGetProperty(model,node,"data.selected",&value)==UID_OK ? (int)value.number : -1;
    view->initialValue=uidGetProperty(model,node,"data.selectedValue",&value)==UID_OK ? (int)value.number : 0;
    view->pending=!cleared && view->chosen<0 && (byValue || view->initialIndex>=0);
    view->syncing=1;
    (void)xuiCheckBoxSetChecked(view->fields[BY_VALUE],byValue);
    view->syncing=0;
    result=uidComboStyle(view->preview,model,node,1,0);
    if (!result) result=render(view);
    uidFree(view->initialItems);
    view->initialItems=NULL;
    if (!result) result=uidComboItemsWrite(&view->items,&view->initialItems);
    if (result) return result;
    view->initialChoice=view->chosen;
    view->initialPending=view->pending;
    view->initialByValue=byValue;
    showDraftStatus(view,view->items.count || view->pending ? "" : "添加选项后可以试选初始值。");
    (void)xideDialogSetFocusRestore(view->window,focus);
    return xideDialogSetOpen(view->window,1);
}

int xideFormComboViewIsOpen(const xide_form_combo_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormComboViewDestroy(xide_form_combo_view *view)
{
    if (!view) return;
    xui_widget standalone[]={view->list,view->preview,view->status};
    for (int i=0;i<FIELD_COUNT;++i)
        if (view->fields[i] && !xuiWidgetGetParent(view->fields[i])) (void)xuiWidgetDestroy(view->fields[i]);
    for (int i=0;i<3;++i)
        if (view->captions[i] && !xuiWidgetGetParent(view->captions[i])) (void)xuiWidgetDestroy(view->captions[i]);
    for (int i=0;i<ACTION_COUNT;++i)
        if (view->actions[i] && !xuiWidgetGetParent(view->actions[i])) (void)xuiWidgetDestroy(view->actions[i]);
    for (size_t i=0;i<sizeof(standalone)/sizeof(*standalone);++i)
        if (standalone[i] && !xuiWidgetGetParent(standalone[i])) (void)xuiWidgetDestroy(standalone[i]);
    if (view->details && !xuiWidgetGetParent(view->details)) (void)xuiWidgetDestroy(view->details);
    if (view->window) xideDialogDestroy(view->window);
    uidComboItemsClear(&view->items);
    uidFree(view->initialItems);
    free(view);
}
