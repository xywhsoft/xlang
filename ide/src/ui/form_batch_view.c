#include "ui/form_batch_view.h"
#include "ui/dialog.h"
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct xide_form_batch_view {
    uid_document *model;
    uid_editor *editor;
    uid_id nodes[UID_MAX_NODES];
    uint64_t identity,revision;
    int count,kind,choice;
    const char *key;
    xui_widget window,field,status,cancel,apply;
};

static void cancelBatch(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_batch_view *view=user;
    (void)xideDialogSetOpen(view->window,0);
}

static int readBatchValue(const xide_form_batch_view *view,uid_value *value)
{
    if (view->choice) {
        if (xuiComboBoxGetSelected(view->field)<0) return UID_INVALID;
        int selected=xuiComboBoxGetSelectedValue(view->field);
        *value=view->kind==UID_BOOL ? uidBool(selected) : uidNumber(selected);
    } else if (view->kind==UID_COLOR) {
        *value=uidColor(xuiColorPickerGetColor(view->field));
    } else {
        const char *text=xuiInputGetText(view->field);
        if (!text || !*text) return UID_INVALID;
        char *end;
        errno=0;
        double number=strtod(text,&end);
        if (end==text || *end || errno==ERANGE || !isfinite(number)) return UID_INVALID;
        *value=uidNumber(number);
    }
    return UID_OK;
}

static void applyBatch(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_batch_view *view=user;
    uid_id selected[UID_MAX_NODES];
    if (!uidAcceptResult(view->model,view->identity,view->revision) ||
        uidEditorSelection(view->editor,selected,UID_MAX_NODES)!=view->count ||
        memcmp(selected,view->nodes,(size_t)view->count*sizeof(*selected))) {
        (void)xuiLabelSetText(view->status,"窗体或选择已变化，请重新打开批量编辑。");
        return;
    }
    uid_value value;
    int result=readBatchValue(view,&value);
    if (!result) result=uidEditorSetSelectionProperty(view->editor,view->key,value);
    if (!result) cancelBatch(NULL,view);
    else (void)xuiLabelSetText(view->status,"该值不适用于所有所选控件，请检查数值或选择。");
}

static void chooseBatchValue(xui_widget widget,int index,int value,void *user)
{
    (void)widget;
    (void)value;
    xide_form_batch_view *view=user;
    (void)xuiWidgetSetEnabled(view->apply,index>=0);
}

static int supportsChoice(const uid_property_desc *property,int value)
{
    if (value<property->minimum || value>property->maximum) return 0;
    if (!property->choice_count) return 1;
    for (int i=0;i<property->choice_count;++i)
        if (property->choices[i].value==value) return 1;
    return 0;
}

#define TRY(CALL) do { int result_=(CALL); if (result_) return result_; } while (0)
static int buildChoice(xide_form_batch_view *view,xide_app *app,const uid_property_desc *const *schemas)
{
    xui_combobox_item_t items[XUI_PROPERTY_GRID_OPTION_CAPACITY];
    int count=0;
    if (view->kind==UID_BOOL) {
        items[count++]=(xui_combobox_item_t){.sText="开启",.iValue=1,.bEnabled=1};
        items[count++]=(xui_combobox_item_t){.sText="关闭",.iValue=0,.bEnabled=1};
    } else {
        int source=0;
        while (!schemas[source]->choice_count) ++source;
        const uid_property_desc *first=schemas[source];
        for (int i=0;i<first->choice_count;++i) {
            uid_choice choice=first->choices[i];
            int common=1;
            for (int j=0;j<view->count && common;++j) common=supportsChoice(schemas[j],choice.value);
            if (common && count<XUI_PROPERTY_GRID_OPTION_CAPACITY)
                items[count++]=(xui_combobox_item_t){.sText=choice.name,.iValue=choice.value,.bEnabled=1};
        }
    }
    xui_combobox_desc_t desc={.iSize=sizeof(desc),.pFont=app->uiFont,.sPlaceholder="选择新值"};
    TRY(xuiComboBoxCreate(app->context,&view->field,&desc));
    TRY(xuiComboBoxSetItemData(view->field,items,count));
    TRY(xuiComboBoxSetSelected(view->field,-1));
    TRY(xuiWidgetSetEnabled(view->field,count>0));
    if (!count) TRY(xuiLabelSetText(view->status,"所选控件没有共同的可用选项。"));
    return xuiComboBoxSetSelect(view->field,chooseBatchValue,view);
}

static int buildBatch(xide_form_batch_view *view,xide_app *app,const uid_property_desc *const *schemas,xui_widget focus)
{
    const uid_property_desc *property=schemas[0];
    char title[192],explanation[192];
    snprintf(title,sizeof(title),"批量编辑 · %s",property->name);
    snprintf(explanation,sizeof(explanation),view->kind==UID_COLOR ?
        "应用后将更新 %d 个控件。色块初始显示首个控件的颜色。" : "应用后将更新所选的 %d 个控件。",view->count);
    TRY(xideDialogCreate(app,&view->window,title,510,235,16));
    TRY(xideDialogSetCancel(view->window,cancelBatch,view));
    TRY(xideDialogFormBegin(view->window,420,170));
    TRY(xideDialogFormText(view->window,explanation));
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=app->uiFont};
    TRY(xuiLabelCreate(app->context,&view->status,&label));
    if (view->choice) {
        TRY(buildChoice(view,app,schemas));
    } else if (view->kind==UID_COLOR) {
        uid_value initial;
        TRY(uidGetProperty(view->model,view->nodes[0],view->key,&initial));
        xui_color_picker_desc_t desc={.iSize=sizeof(desc),.pFont=app->uiFont,.bAlphaEnabled=1,.iColor=(uint32_t)initial.number};
        TRY(xuiColorPickerCreate(app->context,&view->field,&desc));
    } else {
        xui_input_desc_t desc={.iSize=sizeof(desc),.pFont=app->uiFont,.sPlaceholder="输入新数值"};
        TRY(xuiInputCreate(app->context,&view->field,&desc));
    }
    TRY(xuiWidgetSetAccessibleName(view->field,"新值"));
    TRY(xideDialogFormField(view->window,property->name,view->field,NULL,NULL));
    TRY(xideDialogFormBlock(view->window,view->status,24,0));
    xui_button_desc_t button={.iSize=sizeof(button),.pFont=app->uiFont,.sText="取消"};
    TRY(xuiButtonCreate(app->context,&view->cancel,&button));
    TRY(xuiButtonSetClick(view->cancel,cancelBatch,view));
    button.sText="应用";
    TRY(xuiButtonCreate(app->context,&view->apply,&button));
    TRY(xuiButtonSetClick(view->apply,applyBatch,view));
    TRY(xuiWidgetSetEnabled(view->apply,!view->choice));
    const xui_widget actions[]={view->cancel,view->apply};
    TRY(xideDialogFormActions(view->window,actions,2));
    TRY(xideDialogFormEnd(view->window));
    TRY(xideDialogSetFocusRestore(view->window,focus));
    TRY(xideDialogSetOpen(view->window,1));
    return xuiWidgetGetEnabled(view->field) ? xuiSetFocusWidget(app->context,view->field) : UID_OK;
}
#undef TRY

int xideFormBatchViewOpen(xide_form_batch_view **owner,xide_app *app,const uid_context *registry,uid_document *model,
                          uid_editor *editor,const uid_id *nodes,int count,const uid_property_desc *property,xui_widget focus)
{
    if (xideFormBatchViewIsOpen(*owner)) return UID_BUSY;
    if (count<2 || count>UID_MAX_NODES) return UID_INVALID;
    int kind=property->initial.kind;
    if (kind!=UID_BOOL && kind!=UID_COLOR && kind!=UID_NUMBER) return UID_INVALID;
    const uid_property_desc *schemas[UID_MAX_NODES];
    int choices=kind==UID_BOOL;
    for (int i=0;i<count;++i) {
        uid_node_info node;
        if (uidNodeGet(model,nodes[i],&node)!=UID_OK) return UID_INVALID;
        const uid_property_desc *schema=uidFindProperty(registry,node.type,property->id);
        if (!schema || !(schema->flags&UID_MULTIEDIT) || (schema->flags&(UID_READONLY|UID_HIDDEN)) ||
            schema->initial.kind!=kind) return UID_INVALID;
        schemas[i]=schema;
        choices|=schema->choice_count>0;
    }
    xideFormBatchViewDestroy(*owner);
    *owner=NULL;
    xide_form_batch_view *view=calloc(1,sizeof(*view));
    if (!view) return UID_ERROR;
    view->model=model;
    view->editor=editor;
    view->count=count;
    view->kind=kind;
    view->choice=choices;
    view->key=property->id;
    view->identity=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    memcpy(view->nodes,nodes,(size_t)count*sizeof(*nodes));
    int result=buildBatch(view,app,schemas,focus);
    if (result) xideFormBatchViewDestroy(view);
    else *owner=view;
    return result;
}

int xideFormBatchViewIsOpen(const xide_form_batch_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormBatchViewDestroy(xide_form_batch_view *view)
{
    if (!view) return;
    const xui_widget widgets[]={view->field,view->status,view->cancel,view->apply};
    for (size_t i=0;i<sizeof(widgets)/sizeof(*widgets);++i)
        if (widgets[i] && !xuiWidgetGetParent(widgets[i])) (void)xuiWidgetDestroy(widgets[i]);
    xideDialogDestroy(view->window);
    free(view);
}
