#include "ui/form_terminal_view.h"
#include "ui/dialog.h"
#include "designer/uid/uid_picker.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PREVIEW, READ_SELECTION, RESET, CANCEL, APPLY, ACTIONS };
enum { SWATCHES=16 };

struct xide_form_terminal_view {
    xide_app *app;
    uid_document *model;
    uid_id id;
    uint64_t modelId,revision;
    int part,index,syncing;
    uid_terminal_edit data;
    xui_widget window,preview,status,bank,color,text,active;
    xui_widget fields[UID_TERMINAL_COMMANDS],swatches[SWATCHES],actions[ACTIONS];
};

static const char *const pointLabels[]={"起始行","起始列","结束行","结束列"};
static const char *const commandLabels[]={"复制","粘贴","全选","清空屏幕","清空回滚历史","查找"};

static void status(xide_form_terminal_view *view,const char *message)
{
    (void)xuiLabelSetText(view->status,message);
    xgeRenderRequest();
}

static void closeView(xide_form_terminal_view *view)
{
    if (view->color) (void)xuiColorPickerClose(view->color);
    if (view->bank) (void)xuiComboBoxClose(view->bank);
    (void)xideDialogSetOpen(view->window,0);
}

static void cancel(xui_widget widget,void *user)
{
    (void)widget;
    closeView(user);
}

static uint32_t sampleColor(const xide_form_terminal_view *view,int index)
{
    return view->data.custom[index] ? view->data.colors[index] : uidTerminalDefaultColor(index);
}

static void updatePalette(xide_form_terminal_view *view)
{
    view->syncing=1;
    int start=(view->index/16)*16;
    for (int i=0;i<SWATCHES;++i) {
        int index=start+i;
        uint32_t color=sampleColor(view,index);
        unsigned red=color>>24,green=(color>>16)&255,blue=(color>>8)&255;
        uint32_t fg=(red*299+green*587+blue*114)>=145000 ? 0x151B24FFu : 0xFFFFFFFFu;
        char label[16];
        snprintf(label,sizeof(label),index==view->index ? "[%d]" : "%d",index);
        (void)xuiButtonSetText(view->swatches[i],label);
        const xui_style_property_t props[]={
            {.iSize=sizeof(xui_style_property_t),.sName="button.normal_color",
             .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=color|255}},
            {.iSize=sizeof(xui_style_property_t),.sName="button.text_color",
             .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=fg}}
        };
        (void)xuiWidgetSetInlineStyle(view->swatches[i],props,2);
    }
    (void)xuiColorPickerSetColor(view->color,sampleColor(view,view->index));
    (void)xuiWidgetSetEnabled(view->actions[RESET],view->data.custom[view->index]);
    view->syncing=0;
    xgeRenderRequest();
}

static int collect(xide_form_terminal_view *view)
{
    if (view->part==UID_TERMINAL_SELECTION) {
        view->data.selected=xuiCheckBoxGetChecked(view->active)!=0;
        for (int i=0;i<4;++i) {
            if (xuiNumericInputCommit(view->fields[i])!=XUI_OK) return 0;
            view->data.points[i]=(int)xuiNumericInputGetValue(view->fields[i])-1;
        }
    }
    if (view->part==UID_TERMINAL_MENU) {
        for (int i=0;i<UID_TERMINAL_COMMANDS;++i) {
            const char *text=xuiInputGetText(view->fields[i]);
            if (!text || strlen(text)>UID_MAX_TEXT) return 0;
            strcpy(view->data.titles[i],text);
        }
    }
    return 1;
}

static int render(xide_form_terminal_view *view)
{
    uid_terminal_style style=uidTerminalStyle(view->model,view->id,1);
    if (view->text) style.text=xuiTextEditGetText(view->text);
    int result=uidTerminalApply(view->preview,&style,&view->data);
    status(view,result ? "无法刷新终端预览。" : view->part==UID_TERMINAL_SELECTION ?
           "可在预览中拖选文字，也可按住 Alt 在设计画布上拖选。" : "");
    return result;
}

static void paletteBank(xui_widget widget,int index,int value,void *user)
{
    (void)widget;
    (void)value;
    xide_form_terminal_view *view=user;
    if (view->syncing || index<0 || index>=16) return;
    view->index=index*16;
    updatePalette(view);
}

static void swatch(xui_widget widget,void *user)
{
    xide_form_terminal_view *view=user;
    for (int i=0;i<SWATCHES;++i) if (widget==view->swatches[i]) {
        view->index=(view->index/16)*16+i;
        updatePalette(view);
        return;
    }
}

static void changeColor(xui_widget widget,uint32_t color,void *user)
{
    (void)widget;
    xide_form_terminal_view *view=user;
    if (view->syncing || color==sampleColor(view,view->index)) return;
    view->data.custom[view->index]=1;
    view->data.colors[view->index]=color;
    updatePalette(view);
    (void)render(view);
}

static void showPoints(xide_form_terminal_view *view)
{
    for (int i=0;i<4;++i) (void)xuiNumericInputSetValue(view->fields[i],(float)(view->data.points[i]+1));
    (void)xuiCheckBoxSetChecked(view->active,view->data.selected);
}

static void apply(xide_form_terminal_view *view)
{
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        status(view,"窗体已更新，请重新打开终端属性表单。");
        return;
    }
    if (!collect(view)) { status(view,"请检查输入值。"); return; }
    char *json=NULL;
    int result;
    if (view->text)
        result=uidSetProperty(view->model,view->id,"data.text",uidString(xuiTextEditGetText(view->text)));
    else {
        result=uidTerminalWrite(&view->data,view->part,&json);
        if (!result) result=uidSetProperty(view->model,view->id,uidTerminalKeys[view->part],uidArray(json));
    }
    uidFree(json);
    if (!result) closeView(view);
    else status(view,"无法保存终端属性。");
}

static void action(xui_widget widget,void *user)
{
    xide_form_terminal_view *view=user;
    if (widget==view->actions[CANCEL]) { closeView(view); return; }
    if (widget==view->actions[APPLY]) { apply(view); return; }
    if (widget==view->actions[RESET]) {
        if (view->index>=16 && xuiTerminalSetPalette(view->preview,view->index,uidTerminalDefaultColor(view->index))) {
            status(view,"无法恢复此色块。");
            return;
        }
        view->data.custom[view->index]=0;
        updatePalette(view);
        (void)render(view);
        return;
    }
    if (widget==view->actions[READ_SELECTION]) {
        int *p=view->data.points;
        if (xuiTerminalGetSelectionRange(view->preview,p,p+1,p+2,p+3)!=XUI_OK) return;
        view->data.selected=p[0]>=0 && p[2]>=0;
        if (!view->data.selected) memset(p,0,sizeof(view->data.points));
        showPoints(view);
        status(view,view->data.selected ? "" : "预览中没有选区。");
        return;
    }
    if (!collect(view)) { status(view,"请检查输入值。"); return; }
    if (render(view)==XUI_OK && view->part==UID_TERMINAL_MENU) {
        xui_rect_t bounds=xuiWidgetGetWorldRect(view->preview);
        (void)xuiTerminalOpenMenu(view->preview,bounds.fX+20,bounds.fY+24);
    }
}

#define TRY(CALL) do { int result_=(CALL); if (result_) return result_; } while (0)
static int makeAction(xide_form_terminal_view *view,int index,const char *text)
{
    const xui_button_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.sText=text};
    TRY(xuiButtonCreate(view->app->context,&view->actions[index],&desc));
    return xuiButtonSetClick(view->actions[index],action,view);
}

static int paletteFields(xide_form_terminal_view *view)
{
    const xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=view->app->uiFont};
    TRY(xuiComboBoxCreate(view->app->context,&view->bank,&combo));
    char captions[16][32];
    const char *options[16];
    for (int i=0;i<16;++i) {
        snprintf(captions[i],sizeof(captions[i]),"%d – %d",16*i,16*i+15);
        options[i]=captions[i];
    }
    TRY(xuiComboBoxSetItems(view->bank,options,16));
    TRY(xuiComboBoxSetSelect(view->bank,paletteBank,view));
    TRY(xideDialogFormField(view->window,"ANSI 编号",view->bank,NULL,NULL));
    for (int i=0;i<SWATCHES;++i) {
        const xui_button_desc_t button={.iSize=sizeof(button),.pFont=view->app->uiFont};
        TRY(xuiButtonCreate(view->app->context,&view->swatches[i],&button));
        TRY(xuiButtonSetClick(view->swatches[i],swatch,view));
    }
    for (int i=0;i<SWATCHES;i+=8) TRY(xideDialogFormRow(view->window,view->swatches+i,8,30,0));
    TRY(uidColorPickerCreate(view->app->context,view->app->uiFont,&view->color));
    TRY(xuiWidgetSetAccessibleName(view->color,"编辑 ANSI 色块"));
    TRY(xuiColorPickerSetChange(view->color,changeColor,view));
    TRY(xideDialogFormField(view->window,"当前颜色",view->color,NULL,NULL));
    TRY(makeAction(view,RESET,"恢复此色块默认值"));
    return xideDialogFormRow(view->window,view->actions+RESET,1,30,0);
}

static int selectionFields(xide_form_terminal_view *view)
{
    const xui_checkbox_desc_t check={.iSize=sizeof(check),.pFont=view->app->uiFont,.sText="启用初始选区",.bUseBuiltinAtlas=1};
    TRY(xuiCheckBoxCreate(view->app->context,&view->active,&check));
    TRY(xideDialogFormBlock(view->window,view->active,26,0));
    for (int i=0;i<4;++i) {
        const xui_numeric_input_desc_t number={.iSize=sizeof(number),.pFont=view->app->uiFont,
            .fMin=1,.fMax=UID_TERMINAL_COORD_LIMIT,.fValue=1,.fStep=1,.bInteger=1};
        TRY(xuiNumericInputCreate(view->app->context,&view->fields[i],&number));
        TRY(xideDialogFormField(view->window,pointLabels[i],view->fields[i],NULL,NULL));
    }
    TRY(makeAction(view,PREVIEW,"预览初始选区"));
    TRY(makeAction(view,READ_SELECTION,"使用拖选的预览选区"));
    return xideDialogFormRow(view->window,view->actions,2,30,0);
}

static int menuFields(xide_form_terminal_view *view)
{
    for (int i=0;i<UID_TERMINAL_COMMANDS;++i) {
        const xui_input_desc_t input={.iSize=sizeof(input),.pFont=view->app->uiFont,.iMaxLength=UID_MAX_TEXT,.sPlaceholder="使用默认标题"};
        TRY(xuiInputCreate(view->app->context,&view->fields[i],&input));
        TRY(xuiWidgetSetAccessibleName(view->fields[i],commandLabels[i]));
        TRY(xideDialogFormField(view->window,commandLabels[i],view->fields[i],NULL,NULL));
    }
    TRY(makeAction(view,PREVIEW,"预览右键菜单"));
    return xideDialogFormRow(view->window,view->actions,1,30,0);
}

static int build(xide_form_terminal_view *view)
{
    const char *const titles[]={"Terminal ANSI 调色板","Terminal 初始选区","Terminal 右键菜单标题","Terminal 多行内容"};
    xide_app *app=view->app;
    TRY(xideDialogCreate(app,&view->window,titles[view->part],690,614,14));
    TRY(xideDialogSetCancel(view->window,cancel,view));
    TRY(xideDialogFormBegin(view->window,638,530));
    const xui_terminal_desc_t terminal={.iSize=sizeof(terminal),.pFont=app->uiFont};
    TRY(xuiTerminalCreate(app->context,&view->preview,&terminal));
    TRY(xuiWidgetSetAccessibleName(view->preview,"原生终端预览"));
    TRY(xideDialogFormBlock(view->window,view->preview,138,0));
    if (view->part==UID_TERMINAL_PALETTE) TRY(paletteFields(view));
    else if (view->part==UID_TERMINAL_SELECTION) TRY(selectionFields(view));
    else if (view->part==UID_TERMINAL_MENU) TRY(menuFields(view));
    else {
        const xui_text_edit_desc_t text={.iSize=sizeof(text),.pFont=app->uiFont,.iMaxLength=UID_MAX_TEXT};
        TRY(xuiTextEditCreate(app->context,&view->text,&text));
        TRY(xuiWidgetSetAccessibleName(view->text,"多行终端内容"));
        TRY(xideDialogFormBlock(view->window,view->text,220,1));
        TRY(makeAction(view,PREVIEW,"更新终端预览"));
        TRY(xideDialogFormRow(view->window,view->actions,1,30,0));
    }
    const xui_label_desc_t label={.iSize=sizeof(label),.pFont=app->uiFont};
    TRY(xuiLabelCreate(app->context,&view->status,&label));
    TRY(xideDialogFormBlock(view->window,view->status,26,0));
    TRY(makeAction(view,CANCEL,"取消"));
    TRY(makeAction(view,APPLY,"应用"));
    TRY(xideDialogFormActions(view->window,view->actions+CANCEL,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

int xideFormTerminalViewOpen(xide_form_terminal_view **owner,xide_app *app,uid_document *model,
                             uid_id id,int part,xui_widget focus)
{
    if (part<0 || part>=XIDE_TERMINAL_FORMS) return UID_INVALID;
    xide_form_terminal_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->part=part;
        view->app=app;
        int result=build(view);
        if (result) { xideFormTerminalViewDestroy(view); return result; }
        *owner=view;
    }
    if (xideFormTerminalViewIsOpen(view)) return UID_BUSY;
    uid_terminal_edit data;
    int result=uidTerminalLoad(model,id,&data);
    if (result) return result;
    for (int i=16;i<UID_TERMINAL_COLORS_COUNT;++i) {
        if (view->data.custom[i] && !data.custom[i]) {
            result=xuiTerminalSetPalette(view->preview,i,uidTerminalDefaultColor(i));
            if (result) return result;
        }
    }
    view->data=data;
    view->model=model;
    view->id=id;
    view->modelId=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    if (part==UID_TERMINAL_PALETTE) {
        view->index=0;
        view->syncing=1;
        (void)xuiComboBoxSetSelected(view->bank,0);
        updatePalette(view);
    } else if (part==UID_TERMINAL_SELECTION) showPoints(view);
    else if (part==UID_TERMINAL_MENU) {
        for (int i=0;i<UID_TERMINAL_COMMANDS;++i) (void)xuiInputSetText(view->fields[i],view->data.titles[i]);
    } else {
        uid_terminal_style style=uidTerminalStyle(model,id,1);
        (void)xuiTextEditSetText(view->text,style.text);
    }
    (void)xideDialogSetFocusRestore(view->window,focus);
    result=xideDialogSetOpen(view->window,1);
    if (!result) result=render(view);
    if (result) closeView(view);
    return result;
}

int xideFormTerminalViewIsOpen(const xide_form_terminal_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

static void destroyDetached(xui_widget widget)
{
    if (widget && !xuiWidgetGetParent(widget)) (void)xuiWidgetDestroy(widget);
}

void xideFormTerminalViewDestroy(xide_form_terminal_view *view)
{
    if (!view) return;
    const xui_widget widgets[]={view->preview,view->status,view->bank,view->color,view->text,view->active};
    for (size_t i=0;i<sizeof(widgets)/sizeof(*widgets);++i) destroyDetached(widgets[i]);
    for (int i=0;i<UID_TERMINAL_COMMANDS;++i) destroyDetached(view->fields[i]);
    for (int i=0;i<SWATCHES;++i) destroyDetached(view->swatches[i]);
    for (int i=0;i<ACTIONS;++i) destroyDetached(view->actions[i]);
    xideDialogDestroy(view->window);
    free(view);
}
