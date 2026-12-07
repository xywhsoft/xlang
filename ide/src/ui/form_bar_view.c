#include "ui/form_bar_view.h"
#include "ui/dialog.h"
#include "ui/file_dialog.h"
#include "designer/uid/uid_bar.h"
#include "platform/path.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ADD, DELETE, UP, DOWN, MARK, CLEAR_MARK, BROWSE, CANCEL, APPLY, ACTIONS };
enum { TEXT, TOOLTIP, ICON, VALUE, GROUP, CROP_X, CROP_Y, CROP_W, CROP_H, WIDTH, FLEX, MINIMUM, MAXIMUM, PROGRESS, FIELDS };
enum { ENABLED, FLAG, CHECKS };

struct xide_form_bar_view {
    xide_app *app;
    uid_document *model;
    uid_id node;
    uint64_t modelId, revision;
    int kind, selected, hover, syncing;
    char *directory;
    uid_bar_items items;
    char *initialItems;
    int initialHover;
    xui_surface icons[XUI_TOOLBAR_ITEM_CAPACITY];
    xui_file_dialog picker;
    xui_widget window, preview, list, type, section, status, inputs[FIELDS], checks[CHECKS], buttons[ACTIONS];
};

static const char *fieldLabels[]={"文字","悬停提示","图标文件","命令值","分组编号","裁剪 X","裁剪 Y","裁剪宽度","裁剪高度",
    "条目宽度","伸缩权重","进度最小值","进度最大值","当前进度"};
static const char *toolbarTypes[]={"按钮","开关","分隔线"};
static const char *statusTypes[]={"文字","进度","留白"};

static int toolbar(const xide_form_bar_view *view) { return view->kind==UID_BAR_TOOLBAR; }

static uid_bar_item *selected(xide_form_bar_view *view) {
    return view->selected>=0 && view->selected<view->items.count ? &view->items.items[view->selected] : NULL;
}

static void message(xide_form_bar_view *view, const char *text)
{
    (void)xuiLabelSetText(view->status,text);
    xgeRenderRequest();
}

static char *assetPath(const char *source, void *user)
{
    xide_form_bar_view *view=user;
    return xidePathResolve(view->directory,source);
}

static void paint(xide_form_bar_view *view)
{
    const uid_bar_item *item=selected(view);
    (void)xuiWidgetSetEnabled(view->buttons[MARK],item && item->enabled && item->type!=2 &&
                              (toolbar(view) || item->flag));
    int result=uidBarPopulate(view->preview,view->model,view->node,view->kind,&view->items,1,1,view->icons,assetPath,view);
    if (!result) {
        if (toolbar(view)) result=xuiToolbarSetHoverIndex(view->preview,view->selected);
        else result=xuiStatusBarSetHoverIndex(view->preview,view->selected);
    }
    message(view,result ? "无法预览条目，请检查属性。" : "");
}

static double *numericField(uid_bar_item *item, int field)
{
    switch (field) {
    case CROP_X: return &item->x;
    case CROP_Y: return &item->y;
    case CROP_W: return &item->w;
    case CROP_H: return &item->h;
    case WIDTH: return &item->width;
    case FLEX: return &item->flex;
    case MINIMUM: return &item->minimum;
    case MAXIMUM: return &item->maximum;
    case PROGRESS: return &item->progress;
    default: return NULL;
    }
}

static int readNumber(xui_widget input, double minimum, double maximum, double *out)
{
    const char *text=xuiInputGetText(input);
    if (!text || !*text) { *out=0; return 1; }
    char *end;
    double value=strtod(text,&end);
    if (end==text || *end || !isfinite(value) || value<minimum || value>maximum) return 0;
    *out=value;
    return 1;
}

static int readInteger(xui_widget input, int *out)
{
    double number;
    if (!readNumber(input,INT_MIN,INT_MAX,&number) || floor(number)!=number) return 0;
    *out=(int)number;
    return 1;
}

static int readTexts(xide_form_bar_view *view, uid_bar_item *item, int last)
{
    char **fields[]={&item->text,&item->tooltip,&item->icon}, *replacement[3]={0};
    int changed[3]={0};
    for (int i=0;i<=last;++i) {
        const char *text=xuiInputGetText(view->inputs[i]);
        if (!text || strlen(text)>UID_MAX_TEXT) goto fail;
        if (!strcmp(*fields[i] ? *fields[i] : "",text)) continue;
        changed[i]=1;
        if (*text && !(replacement[i]=_strdup(text))) goto fail;
    }
    for (int i=0;i<=last;++i) {
        if (!changed[i]) continue;
        free(*fields[i]);
        *fields[i]=replacement[i];
    }
    return 1;
fail:
    for (int i=0;i<3;++i) free(replacement[i]);
    return 0;
}

static int collect(xide_form_bar_view *view)
{
    uid_bar_item *item=selected(view);
    if (!item) return 1;
    uid_bar_item next=*item;
    next.type=xuiComboBoxGetSelected(view->type);
    next.enabled=xuiCheckBoxGetChecked(view->checks[ENABLED]);
    next.flag=xuiCheckBoxGetChecked(view->checks[FLAG]);
    if (!readInteger(view->inputs[VALUE],&next.value)) goto invalid;
    if (toolbar(view)) {
        if (!readInteger(view->inputs[GROUP],&next.group) || next.group<0) goto invalid;
        for (int i=CROP_X;i<=CROP_H;++i)
            if (!readNumber(view->inputs[i],i<=CROP_Y ? -32768 : 0,32768,numericField(&next,i))) goto invalid;
    } else {
        next.section=xuiComboBoxGetSelected(view->section);
        for (int i=WIDTH;i<=PROGRESS;++i)
            if (!readNumber(view->inputs[i],i<=FLEX ? 0 : -1e30,i<=FLEX ? 16384 : 1e30,numericField(&next,i))) goto invalid;
    }
    if (!readTexts(view,&next,toolbar(view) ? ICON : TEXT)) goto invalid;
    *item=next;
    return 1;
invalid:
    message(view,"请检查文字、编号和尺寸。");
    return 0;
}

static void numberText(xui_widget input, double value)
{
    char text[48];
    snprintf(text,sizeof(text),"%.15g",value);
    (void)xuiInputSetText(input,text);
}

static void showSelection(xide_form_bar_view *view)
{
    uid_bar_item *item=selected(view);
    int present=item!=NULL, tool=toolbar(view), type=present ? item->type : -1;
    view->syncing=1;
    (void)xuiWidgetSetVisible(view->type,present);
    if (view->section) (void)xuiWidgetSetVisible(view->section,present);
    (void)xuiWidgetSetVisible(view->checks[ENABLED],present && type!=2);
    (void)xuiWidgetSetVisible(view->checks[FLAG],present && (tool ? type==1 : type!=2));
    (void)xuiWidgetSetVisible(view->inputs[TEXT],present && type!=2);
    (void)xuiWidgetSetVisible(view->inputs[VALUE],present && type!=2);
    if (tool) {
        for (int i=TOOLTIP;i<=CROP_H;++i)
            (void)xuiWidgetSetVisible(view->inputs[i],present && type!=2);
        (void)xuiWidgetSetVisible(view->buttons[BROWSE],present && type!=2);
    } else {
        for (int i=WIDTH;i<=PROGRESS;++i)
            (void)xuiWidgetSetVisible(view->inputs[i],present && (i<=FLEX || type==1));
    }
    if (present) {
        (void)xuiComboBoxSetSelected(view->type,item->type);
        (void)xuiCheckBoxSetChecked(view->checks[ENABLED],item->enabled);
        (void)xuiCheckBoxSetChecked(view->checks[FLAG],item->flag);
        (void)xuiInputSetText(view->inputs[TEXT],item->text ? item->text : "");
        numberText(view->inputs[VALUE],item->value);
        if (tool) {
            (void)xuiInputSetText(view->inputs[TOOLTIP],item->tooltip ? item->tooltip : "");
            (void)xuiInputSetText(view->inputs[ICON],item->icon ? item->icon : "");
            numberText(view->inputs[GROUP],item->group);
            for (int i=CROP_X;i<=CROP_H;++i) numberText(view->inputs[i],*numericField(item,i));
        } else {
            (void)xuiComboBoxSetSelected(view->section,item->section);
            for (int i=WIDTH;i<=PROGRESS;++i) numberText(view->inputs[i],*numericField(item,i));
        }
    }
    (void)xuiWidgetSetEnabled(view->buttons[ADD],view->items.count<uidBarLimit(view->kind));
    (void)xuiWidgetSetEnabled(view->buttons[DELETE],present);
    (void)xuiWidgetSetEnabled(view->buttons[UP],view->selected>0);
    (void)xuiWidgetSetEnabled(view->buttons[DOWN],present && view->selected+1<view->items.count);
    (void)xuiWidgetSetEnabled(view->buttons[CLEAR_MARK],view->hover>=0);
    view->syncing=0;
    xideDialogLayoutAll(view->app);
}

static int refreshOrder(xide_form_bar_view *view)
{
    const char *labels[UID_BAR_LIMIT];
    char rows[UID_BAR_LIMIT][100];
    const char **types=toolbar(view) ? toolbarTypes : statusTypes;
    const char *sections[]={"左","中","右"};
    for (int i=0;i<view->items.count;++i) {
        const uid_bar_item *item=&view->items.items[i];
        const char *text=item->text ? item->text : "";
        size_t bytes=strlen(text);
        if (bytes>52) {
            bytes=52;
            while (((unsigned char)text[bytes]&0xc0)==0x80) --bytes;
        }
        snprintf(rows[i],sizeof(rows[i]),"%s%d  %s%s  %.*s",i==view->hover ? "● " : "",i+1,
            toolbar(view) ? "" : sections[item->section],types[item->type],(int)bytes,text);
        labels[i]=rows[i];
    }
    int result=xuiListViewSetItems(view->list,labels,view->items.count);
    return result ? result : xuiListViewSetSelected(view->list,view->selected);
}

static void refresh(xide_form_bar_view *view, int index)
{
    view->selected=view->items.count ? index<view->items.count ? index : view->items.count-1 : -1;
    view->syncing=1;
    (void)refreshOrder(view);
    view->syncing=0;
    showSelection(view);
    paint(view);
}

static void selectItem(xui_widget widget, int index, void *user)
{
    (void)widget;
    xide_form_bar_view *view=user;
    if (view->syncing || index<0 || index>=view->items.count || index==view->selected) return;
    if (collect(view)) refresh(view,index);
    else {
        view->syncing=1;
        (void)xuiListViewSetSelected(view->list,view->selected);
        view->syncing=0;
    }
}

static int previewClick(xui_widget widget, const xui_event_t *event, void *user)
{
    xide_form_bar_view *view=user;
    if (event->iPhase!=XUI_EVENT_PHASE_TARGET || event->iButton!=XUI_POINTER_BUTTON_LEFT) return XUI_OK;
    int index=uidBarVisualItemAt(widget,view->kind,event->fX,event->fY);
    if (index<0) return XUI_OK;
    selectItem(view->list,index,view);
    return XUI_EVENT_DISPATCH_STOP;
}

static void edit(xui_widget widget, const char *text, void *user)
{
    (void)widget;
    (void)text;
    xide_form_bar_view *view=user;
    if (view->syncing || !collect(view)) return;
    float scroll=xuiListViewGetScroll(view->list);
    view->syncing=1;
    int result=refreshOrder(view);
    if (!result) result=xuiListViewSetScroll(view->list,scroll);
    view->syncing=0;
    paint(view);
    if (result) message(view,"无法刷新条目顺序。");
}

static void choose(xui_widget widget, int index, int value, void *user)
{
    (void)index;
    (void)value;
    xide_form_bar_view *view=user;
    if (view->syncing || !collect(view)) return;
    if (widget==view->type || widget==view->section) refresh(view,view->selected);
    else paint(view);
}

static void toggle(xui_widget widget, int state, void *user)
{
    (void)state;
    edit(widget,NULL,user);
}

static void picked(xide_app *app, const char *path, void *user)
{
    (void)app;
    xide_form_bar_view *view=user;
    view->picker=NULL;
    if (!path || !xideFormBarViewIsOpen(view)) return;
    char *relative=xidePathRelative(view->directory,path);
    (void)xuiInputSetText(view->inputs[ICON],relative ? relative : path);
    free(relative);
    edit(view->inputs[ICON],NULL,view);
}

static void apply(xide_form_bar_view *view)
{
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        message(view,"窗体已更新，请重新打开条目表单。");
        return;
    }
    char *json=NULL;
    int result=uidBarItemsWrite(&view->items,view->kind,&json);
    if (!result && (view->hover!=view->initialHover || strcmp(json,view->initialItems))) {
        uid_change changes[]={{view->node,"data.items",uidArray(json)},{view->node,"data.hoverIndex",uidNumber(view->hover)}};
        result=uidSetProperties(view->model,changes,2);
    }
    uidFree(json);
    if (!result) (void)xideDialogSetOpen(view->window,0);
    else message(view,"无法应用条目修改。");
}

static void action(xui_widget widget, void *user)
{
    xide_form_bar_view *view=user;
    if (widget==view->buttons[CANCEL]) { (void)xideDialogSetOpen(view->window,0); return; }
    int index=view->selected;
    if (widget==view->buttons[DELETE] && selected(view)) {
        uidBarItemClear(&view->items.items[index]);
        memmove(view->items.items+index,view->items.items+index+1,(size_t)(--view->items.count-index)*sizeof(view->items.items[0]));
        if (view->hover==index) view->hover=-1;
        else if (view->hover>index) --view->hover;
        refresh(view,index);
        return;
    }
    if (!collect(view)) return;
    if (widget==view->buttons[APPLY]) { apply(view); return; }
    if (widget==view->buttons[BROWSE]) {
        if (xideFileDialogChoose(view->app,view->window,XUI_FILE_DIALOG_MODE_OPEN_FILE,"选择工具栏图标",
            "图片|*.png;*.jpg;*.jpeg;*.bmp;*.webp;*.ico|所有文件|*.*",view->directory,NULL,picked,view))
            view->picker=xideFileDialogCurrent(view->app);
        return;
    }
    if (widget==view->buttons[MARK]) view->hover=index;
    else if (widget==view->buttons[CLEAR_MARK]) view->hover=-1;
    else if (widget==view->buttons[ADD] && view->items.count<uidBarLimit(view->kind)) {
        int value=1;
        for (int i=0;i<view->items.count;++i)
            if (view->items.items[i].value>=value && view->items.items[i].value<INT_MAX)
                value=view->items.items[i].value+1;
        char *name=_strdup(toolbar(view) ? "新按钮" : "新状态");
        if (!name) { message(view,"无法添加条目。"); return; }
        index=view->items.count++;
        uidBarItemInit(&view->items.items[index],view->kind,0,value);
        view->items.items[index].text=name;
    } else if (selected(view)) {
        int next=index+(widget==view->buttons[UP] ? -1 : 1);
        if (next<0 || next>=view->items.count) return;
        uid_bar_item moved=view->items.items[index];
        view->items.items[index]=view->items.items[next];
        view->items.items[next]=moved;
        if (view->hover==index) view->hover=next;
        else if (view->hover==next) view->hover=index;
        index=next;
    }
    refresh(view,index);
}

#define TRY(call) do { int result_=(call); if (result_!=XUI_OK) return result_; } while (0)
static int buildChoice(xide_form_bar_view *view, xui_widget *out, const char *label, const char **options)
{
    xui_combobox_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont};
    TRY(xuiComboBoxCreate(view->app->context,out,&desc));
    TRY(xuiComboBoxSetItems(*out,options,3));
    TRY(xuiWidgetSetAccessibleName(*out,label));
    TRY(xuiComboBoxSetSelect(*out,choose,view));
    return xideDialogFormField(view->window,label,*out,NULL,NULL);
}

static int buildInput(xide_form_bar_view *view, int field)
{
    xui_input_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,
        .sPlaceholder=field==WIDTH ? "0 为自动或按权重分配" : NULL};
    TRY(xuiInputCreate(view->app->context,&view->inputs[field],&desc));
    TRY(xuiWidgetSetAccessibleName(view->inputs[field],fieldLabels[field]));
    TRY(xuiInputSetChange(view->inputs[field],edit,view));
    return xideDialogFormField(view->window,fieldLabels[field],view->inputs[field],field==ICON ? view->buttons[BROWSE] : NULL,NULL);
}

static int buildView(xide_form_bar_view *view)
{
    xui_context context=view->app->context;
    xui_font font=view->app->uiFont;
    int tool=toolbar(view);
    TRY(xideDialogCreate(view->app,&view->window,tool ? "工具栏条目" : "状态栏条目",760,746,14));
    TRY(xideDialogFormBegin(view->window,540,470));
    if (tool) {
        xui_toolbar_desc_t desc={.iSize=sizeof(desc),.pFont=font};
        TRY(xuiToolbarCreate(context,&view->preview,&desc));
    } else {
        xui_statusbar_desc_t desc={.iSize=sizeof(desc),.pFont=font};
        TRY(xuiStatusBarCreate(context,&view->preview,&desc));
    }
    TRY(xuiWidgetSetAccessibleName(view->preview,"条目预览"));
    TRY(xuiWidgetSetEventHandler(view->preview,XUI_EVENT_POINTER_DOWN,previewClick,view));
    TRY(xideDialogFormBlock(view->window,view->preview,tool ? 114 : 32,1));
    xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=font,.fItemHeight=26};
    TRY(xuiListViewCreate(context,&view->list,&list));
    TRY(xuiWidgetSetAccessibleName(view->list,"条目顺序"));
    TRY(xuiListViewSetSelect(view->list,selectItem,view));
    TRY(xideDialogFormBlock(view->window,view->list,110,1));
    const char *labels[]={"添加","删除","上移","下移","设为初始高亮","清除高亮","选择图标…","取消","应用"};
    for (int i=0;i<ACTIONS;++i) {
        if (i==BROWSE && !tool) continue;
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=font,.sText=labels[i]};
        TRY(xuiButtonCreate(context,&view->buttons[i],&button));
        TRY(xuiButtonSetClick(view->buttons[i],action,view));
    }
    TRY(xideDialogFormRow(view->window,view->buttons,4,30,0));
    TRY(xideDialogFormRow(view->window,view->buttons+MARK,2,30,0));
    TRY(buildChoice(view,&view->type,"条目类型",tool ? toolbarTypes : statusTypes));
    if (!tool) {
        const char *sections[]={"左侧","中间","右侧"};
        TRY(buildChoice(view,&view->section,"分区",sections));
    }
    for (int i=0;i<CHECKS;++i) {
        xui_checkbox_desc_t check={.iSize=sizeof(check),.pFont=font,
            .sText=i==ENABLED ? "启用" : tool ? "初始选中" : "允许点击",.bUseBuiltinAtlas=1};
        TRY(xuiCheckBoxCreate(context,&view->checks[i],&check));
        TRY(xuiCheckBoxSetChange(view->checks[i],toggle,view));
    }
    TRY(xideDialogFormRow(view->window,view->checks,CHECKS,28,0));
    TRY(buildInput(view,TEXT));
    TRY(buildInput(view,VALUE));
    if (tool) {
        TRY(buildInput(view,GROUP));
        TRY(buildInput(view,TOOLTIP));
        TRY(buildInput(view,ICON));
        for (int i=CROP_X;i<=CROP_H;++i) TRY(buildInput(view,i));
    } else {
        for (int i=WIDTH;i<=PROGRESS;++i) TRY(buildInput(view,i));
    }
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=font,.sText=""};
    TRY(xuiLabelCreate(context,&view->status,&label));
    TRY(xideDialogFormBlock(view->window,view->status,22,0));
    TRY(xideDialogFormActions(view->window,view->buttons+CANCEL,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

int xideFormBarViewOpen(xide_form_bar_view **owner, xide_app *app, uid_document *model, uid_id node,
                       int kind, const char *formPath, xui_widget focus, int item)
{
    xide_form_bar_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        view->kind=kind;
        if (buildView(view)!=XUI_OK) { xideFormBarViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormBarViewIsOpen(view)) return UID_BUSY;
    uid_value value, hover;
    if (uidGetProperty(model,node,"data.items",&value) || uidGetProperty(model,node,"data.hoverIndex",&hover))
        return UID_INVALID;
    uidBarItemsClear(&view->items);
    int result=uidBarItemsRead(value.text,kind,&view->items);
    if (result) return result;
    if (item>=view->items.count) return UID_NOT_FOUND;
    view->model=model;
    view->node=node;
    view->modelId=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    view->hover=hover.number>=0 && hover.number<view->items.count ? (int)hover.number : -1;
    free(view->directory);
    view->directory=xidePathDirectory(formPath);
    if (!view->directory) return UID_ERROR;
    refresh(view,item>=0 ? item : view->hover>=0 ? view->hover : 0);
    uidFree(view->initialItems);
    view->initialItems=NULL;
    result=uidBarItemsWrite(&view->items,kind,&view->initialItems);
    if (result) return result;
    view->initialHover=view->hover;
    (void)xideDialogSetFocusRestore(view->window,focus);
    if (xideDialogSetOpen(view->window,1)!=XUI_OK) return UID_ERROR;
    if (item>=0) (void)xuiListViewEnsureVisible(view->list,item);
    return UID_OK;
}

int xideFormBarViewIsOpen(const xide_form_bar_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

static void destroyUnattached(const xui_widget *widgets, size_t count)
{
    for (size_t i=0;i<count;++i)
        if (widgets[i] && !xuiWidgetGetParent(widgets[i])) (void)xuiWidgetDestroy(widgets[i]);
}

void xideFormBarViewDestroy(xide_form_bar_view *view)
{
    if (!view) return;
    if (view->picker && view->picker==xideFileDialogCurrent(view->app)) xideFileDialogDestroy(view->app);
    xui_widget parts[]={view->preview,view->list,view->type,view->section,view->status};
    destroyUnattached(parts,sizeof(parts)/sizeof(*parts));
    destroyUnattached(view->inputs,FIELDS);
    destroyUnattached(view->checks,CHECKS);
    destroyUnattached(view->buttons,ACTIONS);
    if (view->window) xideDialogDestroy(view->window);
    uidBarReleaseIcons(view->app->context,view->icons);
    uidBarItemsClear(&view->items);
    uidFree(view->initialItems);
    free(view->directory);
    free(view);
}
