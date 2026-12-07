#include "ui/form_color_palette_view.h"
#include "designer/uid/uid_picker.h"
#include "ui/dialog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ADD, REMOVE, UP, DOWN, INITIAL, CANCEL, APPLY, BUTTON_COUNT };

struct xide_form_color_palette_view {
    uid_document *model;
    uid_id node;
    uint64_t modelId,revision;
    xui_widget window,list,entry,sample,status,buttons[BUTTON_COUNT];
    uid_color_palette palette;
    int selected,syncing,initialChanged;
    uint32_t initial;
};

static void render(xide_form_color_palette_view *view)
{
    view->syncing=1;
    char labels[XUI_COLOR_PICKER_PALETTE_CAPACITY][16];
    const char *items[XUI_COLOR_PICKER_PALETTE_CAPACITY];
    for (int i=0;i<view->palette.count;++i) {
        snprintf(labels[i],sizeof(labels[i]),"#%08X",(unsigned)view->palette.colors[i]);
        items[i]=labels[i];
    }
    (void)xuiListViewSetItems(view->list,items,view->palette.count);
    (void)xuiListViewSetSelected(view->list,view->selected);
    int index=view->selected;
    if (index>=0) (void)xuiColorPickerSetColor(view->entry,view->palette.colors[index]);
    (void)xuiColorPickerSetColor(view->sample,view->initial);
    (void)xuiColorPickerSetPalette(view->sample,view->palette.colors,view->palette.count);
    (void)xuiWidgetSetEnabled(view->entry,index>=0);
    (void)xuiWidgetSetEnabled(view->buttons[ADD],view->palette.count<XUI_COLOR_PICKER_PALETTE_CAPACITY);
    (void)xuiWidgetSetEnabled(view->buttons[REMOVE],index>=0);
    (void)xuiWidgetSetEnabled(view->buttons[UP],index>0);
    (void)xuiWidgetSetEnabled(view->buttons[DOWN],index>=0 && index+1<view->palette.count);
    (void)xuiWidgetSetEnabled(view->buttons[INITIAL],index>=0);
    view->syncing=0;
    xgeRenderRequest();
}

static void selectColor(xui_widget list,int index,void *user)
{
    (void)list;
    xide_form_color_palette_view *view=user;
    if (view->syncing || index<0 || index>=view->palette.count || index==view->selected) return;
    view->selected=index;
    render(view);
}

static void changeColor(xui_widget widget,uint32_t color,void *user)
{
    (void)widget;
    xide_form_color_palette_view *view=user;
    if (view->syncing || view->selected<0 || view->palette.colors[view->selected]==color) return;
    view->palette.colors[view->selected]=color;
    render(view);
}

static void closeView(xide_form_color_palette_view *view)
{
    (void)xuiColorPickerClose(view->entry);
    (void)xuiColorPickerClose(view->sample);
    (void)xideDialogSetOpen(view->window,0);
}

static void cancelView(xui_widget widget,void *user)
{
    (void)widget;
    closeView(user);
}

static void apply(xide_form_color_palette_view *view)
{
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        (void)xuiLabelSetText(view->status,"窗体已更新，请重新打开色板编辑器。");
        return;
    }
    char *json=NULL;
    int result=uidColorPaletteWrite(&view->palette,&json);
    if (!result) {
        char hex[12];
        snprintf(hex,sizeof(hex),"#%08X",(unsigned)view->initial);
        const uid_change changes[]={
            {view->node,"data.palette",uidArray(json)},
            {view->node,"value.color",uidColor(view->initial)},
            {view->node,"value.hex",uidString(hex)}};
        result=uidSetProperties(view->model,changes,view->initialChanged ? 3 : 1);
    }
    uidFree(json);
    if (result) (void)xuiLabelSetText(view->status,"无法保存色板。");
    else closeView(view);
}

static void action(xui_widget widget,void *user)
{
    xide_form_color_palette_view *view=user;
    if (widget==view->buttons[APPLY]) { apply(view); return; }
    if (widget==view->buttons[CANCEL]) { closeView(view); return; }
    int index=view->selected;
    if (widget==view->buttons[ADD] && view->palette.count<XUI_COLOR_PICKER_PALETTE_CAPACITY) {
        index=view->palette.count++;
        view->palette.colors[index]=view->initial;
    } else if (index<0) return;
    else if (widget==view->buttons[INITIAL]) {
        view->initial=view->palette.colors[index];
        view->initialChanged=1;
    } else if (widget==view->buttons[REMOVE]) {
        memmove(view->palette.colors+index,view->palette.colors+index+1,
            (size_t)(--view->palette.count-index)*sizeof(*view->palette.colors));
        if (index==view->palette.count) --index;
    } else {
        int next=index+(widget==view->buttons[UP] ? -1 : 1);
        if (next<0 || next>=view->palette.count) return;
        uint32_t color=view->palette.colors[index];
        view->palette.colors[index]=view->palette.colors[next];
        view->palette.colors[next]=color;
        index=next;
    }
    view->selected=index;
    render(view);
}

#define TRY(call) do { int result_=(call); if (result_) return result_; } while (0)
static int build(xide_form_color_palette_view *view,xide_app *app)
{
    TRY(xideDialogCreate(app,&view->window,"编辑 ColorPicker 色板",660,480,14));
    TRY(xideDialogSetCancel(view->window,cancelView,view));
    TRY(xideDialogFormBegin(view->window,600,408));
    TRY(uidColorPickerCreate(app->context,app->uiFont,&view->sample));
    TRY(xuiWidgetSetAccessibleName(view->sample,"色板预览"));
    TRY(xideDialogFormField(view->window,"色板预览",view->sample,NULL,NULL));
    xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=app->uiFont,.fItemHeight=26};
    TRY(xuiListViewCreate(app->context,&view->list,&list));
    TRY(xuiWidgetSetAccessibleName(view->list,"预设颜色顺序"));
    TRY(xuiListViewSetSelect(view->list,selectColor,view));
    TRY(xideDialogFormBlock(view->window,view->list,120,1));
    TRY(uidColorPickerCreate(app->context,app->uiFont,&view->entry));
    TRY(xuiWidgetSetAccessibleName(view->entry,"当前色块"));
    TRY(xuiColorPickerSetChange(view->entry,changeColor,view));
    TRY(xideDialogFormField(view->window,"当前色块",view->entry,NULL,NULL));
    const char *const captions[]={"添加颜色","删除","上移","下移","设为初始颜色","取消","应用"};
    for (int i=0;i<BUTTON_COUNT;++i) {
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=app->uiFont,.sText=captions[i]};
        TRY(xuiButtonCreate(app->context,&view->buttons[i],&button));
        TRY(xuiButtonSetClick(view->buttons[i],action,view));
    }
    TRY(xideDialogFormRow(view->window,view->buttons,CANCEL,30,0));
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=app->uiFont};
    TRY(xuiLabelCreate(app->context,&view->status,&label));
    TRY(xideDialogFormBlock(view->window,view->status,24,0));
    TRY(xideDialogFormActions(view->window,view->buttons+CANCEL,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

int xideFormColorPaletteViewOpen(xide_form_color_palette_view **owner,xide_app *app,uid_document *document,uid_id id,xui_widget focus)
{
    xide_form_color_palette_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        if (build(view,app)!=XUI_OK) { xideFormColorPaletteViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormColorPaletteViewIsOpen(view)) return UID_BUSY;
    int result=uidColorPaletteGet(document,id,&view->palette);
    if (!result) result=uidColorPickerStyle(view->sample,document,id,1,1);
    if (result) return result;
    view->model=document;
    view->node=id;
    view->modelId=uidDocumentId(document);
    view->revision=uidDocumentRevision(document);
    view->selected=view->palette.count ? 0 : -1;
    view->initial=xuiColorPickerGetColor(view->sample);
    view->initialChanged=0;
    (void)xuiLabelSetText(view->status,"展开色板预览可试用预设颜色。");
    render(view);
    (void)xideDialogSetFocusRestore(view->window,focus);
    return xideDialogSetOpen(view->window,1);
}

int xideFormColorPaletteViewIsOpen(const xide_form_color_palette_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormColorPaletteViewDestroy(xide_form_color_palette_view *view)
{
    if (!view) return;
    const xui_widget widgets[]={view->list,view->entry,view->sample,view->status};
    for (size_t i=0;i<sizeof(widgets)/sizeof(*widgets);++i)
        if (widgets[i] && !xuiWidgetGetParent(widgets[i])) (void)xuiWidgetDestroy(widgets[i]);
    for (int i=0;i<BUTTON_COUNT;++i)
        if (view->buttons[i] && !xuiWidgetGetParent(view->buttons[i])) (void)xuiWidgetDestroy(view->buttons[i]);
    xideDialogDestroy(view->window);
    free(view);
}
