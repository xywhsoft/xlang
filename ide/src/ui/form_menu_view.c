#include "ui/form_menu_view.h"
#include "ui/dialog.h"
#include "designer/uid/uid_menu.h"
#include "designer/uid/uidesign_xui.h"
#include "platform/path.h"
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ADD_ROOT, ADD_SIBLING, ADD_CHILD, DELETE, UP, DOWN, PREVIEW, CANCEL, APPLY, ACTIONS };
enum { TEXT, SHORTCUT, VALUE, ICON, MNEMONIC, FIELDS };
enum { ENABLED, CHECKED, PREFERRED, DANGER, CHECKS };

struct xide_form_menu_view {
    xide_app *app;
    uid_document *model;
    uid_id node;
    uint64_t model_id, revision;
    int kind, selected, hover_id, open_id, syncing, preview_ready;
    uid_menu_data data;
    char *directory;
    xui_font ownedFont;
    char *initialParts[UID_MENU_PARTS];
    int initialHover, initialOpen;
    uid_menu_popups popups;
    xui_widget window, tree, bar, root_menu, status, type, inputs[FIELDS], checks[CHECKS], buttons[ACTIONS];
};

static const char *const fields[]={"文字","快捷键文字","命令值","图标编号","助记键"};
static const char *const types[]={"普通命令","分隔线","勾选命令","单选命令","子菜单"};

static void status(xide_form_menu_view *view, const char *text)
{
    (void)xuiLabelSetText(view->status,text);
    xgeRenderRequest();
}

static int selectedIndex(const xide_form_menu_view *view)
{
    return uidMenuFind(&view->data,view->selected);
}

static int updatePreviewItem(xide_form_menu_view *view,int index);
static int rebuildPreview(xide_form_menu_view *view);

static int parseInteger(const char *text, int minimum, int maximum, int *out)
{
    errno=0;
    char *end;
    long value=strtol(text,&end,10);
    if (end==text || *end || errno==ERANGE || value<minimum || value>maximum) return 0;
    *out=(int)value;
    return 1;
}

static int collect(xide_form_menu_view *view)
{
    int index=selectedIndex(view);
    if (index<0) return 1;
    uid_menu_item *item=&view->data.items[index], next=*item;
    int title=view->kind==UID_MENU_BAR && !item->parent;
    const char *text=xuiInputGetText(view->inputs[TEXT]);
    if (!parseInteger(xuiInputGetText(view->inputs[VALUE]),INT_MIN,INT_MAX,&next.value)) goto invalid;
    next.enabled=xuiCheckBoxGetChecked(view->checks[ENABLED]);
    if (title) {
        const char *key=xuiInputGetText(view->inputs[MNEMONIC]);
        if (!*key) next.mnemonic=0;
        else if (!key[1] && (unsigned char)*key>=32 && (unsigned char)*key<127) next.mnemonic=(unsigned char)*key;
        else if (!parseInteger(key,0,0x10ffff,&next.mnemonic)) goto invalid;
    } else {
        next.type=xuiComboBoxGetSelected(view->type);
        if (next.type<0 || next.type>XUI_MENU_ITEM_SUBMENU ||
            !parseInteger(xuiInputGetText(view->inputs[ICON]),INT_MIN,INT_MAX,&next.icon)) goto invalid;
        if (next.type!=XUI_MENU_ITEM_SUBMENU && uidMenuChildren(&view->data,item->id)) {
            status(view,"请先移除子菜单中的条目，再修改类型。");
            return 0;
        }
        next.checked=xuiCheckBoxGetChecked(view->checks[CHECKED]);
        next.preferred=xuiCheckBoxGetChecked(view->checks[PREFERRED]);
        next.danger=xuiCheckBoxGetChecked(view->checks[DANGER]);
    }
    const char *shortcut=title ? "" : xuiInputGetText(view->inputs[SHORTCUT]);
    if (strlen(text)>UID_MAX_TEXT || strlen(shortcut)>UID_MAX_TEXT) {
        status(view,"菜单文字或快捷键文字过长。");
        return 0;
    }
    int titleChanged=strcmp(item->text ? item->text : "",text)!=0;
    int shortcutChanged=strcmp(item->shortcut ? item->shortcut : "",shortcut)!=0;
    if (titleChanged) next.text=*text ? _strdup(text) : NULL;
    if (shortcutChanged) next.shortcut=*shortcut ? _strdup(shortcut) : NULL;
    if ((*text && !next.text) || (*shortcut && !next.shortcut)) {
        if (titleChanged) free(next.text);
        if (shortcutChanged) free(next.shortcut);
        status(view,"无法保存条目。");
        return 0;
    }
    if (titleChanged) free(item->text);
    if (shortcutChanged) free(item->shortcut);
    *item=next;
    return 1;
invalid:
    status(view,"请检查条目类型、命令值、图标编号和助记键。");
    return 0;
}

static const char *outlineLabel(const uid_menu_item *item)
{
    if (item->type==XUI_MENU_ITEM_SEPARATOR) return "分隔线";
    return item->text ? item->text : "（未命名）";
}

static void treeRows(const uid_menu_data *data, int parent, int depth, xui_tree_view_node_t *rows, int *count)
{
    for (int i=0;i<data->count;++i) {
        const uid_menu_item *item=&data->items[i];
        if (item->parent!=parent) continue;
        rows[(*count)++]=(xui_tree_view_node_t){.iId=item->id,.iParent=parent ? parent : -1,.iDepth=depth,
            .sText=outlineLabel(item),
            .bExpanded=1,.bEnabled=1,.bHasChildren=uidMenuChildren(data,item->id)>0};
        treeRows(data,item->id,depth+1,rows,count);
    }
}

static int sibling(const uid_menu_data *data, int index, int direction)
{
    for (int i=index+direction;i>=0 && i<data->count;i+=direction)
        if (data->items[i].parent==data->items[index].parent) return i;
    return -1;
}

static void refreshTree(xide_form_menu_view *view)
{
    xui_tree_view_node_t rows[UID_MENU_LIMIT];
    int count=0;
    treeRows(&view->data,0,0,rows,&count);
    if (xuiTreeViewSetNodes(view->tree,rows,count)==XUI_OK)
        (void)xuiTreeViewSetSelected(view->tree,view->selected>0 ? view->selected : -1);
}

static int updateTreeCaption(xide_form_menu_view *view,const uid_menu_item *item)
{
    const xui_tree_view_node_t *node=xuiTreeViewGetNodeById(view->tree,item->id);
    const char *text=outlineLabel(item);
    if (!node) return XUI_ERROR_INVALID_ARGUMENT;
    if (node->sText && !strcmp(node->sText,text)) return XUI_OK;
    int count=xuiTreeViewGetNodeCount(view->tree);
    xui_tree_view_node_t rows[UID_MENU_LIMIT];
    for (int i=0;i<count;++i) {
        rows[i]=*xuiTreeViewGetNode(view->tree,i);
        if (rows[i].iId==item->id) rows[i].sText=text;
    }
    int selected=xuiTreeViewGetSelected(view->tree);
    float scroll=xuiTreeViewGetScroll(view->tree);
    int result=xuiTreeViewSetNodes(view->tree,rows,count);
    if (!result) result=xuiTreeViewSetSelected(view->tree,selected);
    if (!result) result=xuiTreeViewSetScroll(view->tree,scroll);
    return result;
}

static void show(xide_form_menu_view *view)
{
    int index=selectedIndex(view);
    uid_menu_item *item=index<0 ? NULL : &view->data.items[index];
    int title=item && view->kind==UID_MENU_BAR && !item->parent;
    view->syncing=1;
    refreshTree(view);
    (void)xuiWidgetSetEnabled(view->type,item && !title);
    for (int i=0;i<FIELDS;++i) if (view->inputs[i])
        (void)xuiWidgetSetEnabled(view->inputs[i],item && (i==MNEMONIC ? title : !title || i==TEXT || i==VALUE));
    for (int i=0;i<CHECKS;++i) (void)xuiWidgetSetEnabled(view->checks[i],item && (!title || i==ENABLED));
    (void)xuiWidgetSetEnabled(view->buttons[UP],item && sibling(&view->data,index,-1)>=0);
    (void)xuiWidgetSetEnabled(view->buttons[DOWN],item && sibling(&view->data,index,1)>=0);
    (void)xuiWidgetSetEnabled(view->buttons[ADD_CHILD],item && item->type!=XUI_MENU_ITEM_SEPARATOR);
    (void)xuiWidgetSetEnabled(view->buttons[ADD_SIBLING],item!=NULL);
    (void)xuiWidgetSetEnabled(view->buttons[DELETE],item!=NULL);
    if (item) {
        char number[32];
        (void)xuiComboBoxSetSelected(view->type,item->type);
        (void)xuiInputSetText(view->inputs[TEXT],item->text ? item->text : "");
        (void)xuiInputSetText(view->inputs[SHORTCUT],item->shortcut ? item->shortcut : "");
        snprintf(number,sizeof(number),"%d",item->value);
        (void)xuiInputSetText(view->inputs[VALUE],number);
        snprintf(number,sizeof(number),"%d",item->icon);
        (void)xuiInputSetText(view->inputs[ICON],number);
        if (item->mnemonic>=32 && item->mnemonic<127) snprintf(number,sizeof(number),"%c",item->mnemonic);
        else if (item->mnemonic) snprintf(number,sizeof(number),"%d",item->mnemonic);
        else number[0]=0;
        if (view->inputs[MNEMONIC]) (void)xuiInputSetText(view->inputs[MNEMONIC],number);
        const int values[]={item->enabled,item->checked,item->preferred,item->danger};
        for (int i=0;i<CHECKS;++i) (void)xuiCheckBoxSetChecked(view->checks[i],values[i]);
    }
    view->syncing=0;
    status(view,"");
}

static void selectRow(xui_widget widget, int id, void *user)
{
    xide_form_menu_view *view=user;
    if (view->syncing || view->selected==id || uidMenuFind(&view->data,id)<0) return;
    if (collect(view)) {
        int result=updatePreviewItem(view,selectedIndex(view));
        view->selected=id;
        show(view);
        if (result) status(view,"无法刷新菜单预览。");
    } else {
        view->syncing=1;
        (void)xuiTreeViewSetSelected(widget,view->selected);
        view->syncing=0;
    }
}

static void clearPreview(xide_form_menu_view *view)
{
    view->preview_ready=0;
    if (view->bar) (void)xuiMenuBarSetItems(view->bar,NULL,0);
    uidMenuPopupsClear(&view->popups);
    view->root_menu=NULL;
    if (view->ownedFont) {
        if (view->bar) (void)xuiMenuBarSetFont(view->bar,view->app->uiFont);
        view->app->proxy.fontDestroy(&view->app->proxy,view->ownedFont);
        view->ownedFont=NULL;
    }
}

static void dialogChanged(xui_widget widget, int open, void *user)
{
    (void)widget;
    if (!open) clearPreview(user);
}

static char *resolveMenuAsset(const char *asset,void *directory)
{
    return xidePathResolve(directory,asset);
}

static int rebuildPreview(xide_form_menu_view *view)
{
    clearPreview(view);
    const uid_runtime_host host={.size=sizeof(host),.user=view->directory,.asset_path=resolveMenuAsset};
    xui_font font=uidXuiResolveAuthoredFont(view->app->context,view->model,view->node,1,&host,
                                          view->app->uiFont,&view->ownedFont);
    int result=view->bar ? xuiMenuBarSetFont(view->bar,font) : XUI_OK;
    if (!result) result=uidMenuPopulate(view->bar,view->buttons[PREVIEW],font,view->model,view->node,
                                       &view->data,1,UID_MENU_PREVIEW_POPUP,&view->popups,&view->root_menu);
    if (result) clearPreview(view);
    else view->preview_ready=1;
    return result;
}

static int peerIndex(const uid_menu_data *data,int index)
{
    int parent=data->items[index].parent,count=0;
    for (int i=0;i<index;++i) count+=data->items[i].parent==parent;
    return count;
}

static xui_widget previewBranch(const xide_form_menu_view *view,int parent)
{
    if (!parent) return view->root_menu;
    int index=uidMenuFind(&view->data,parent);
    if (index<0) return NULL;
    int owner=view->data.items[index].parent;
    int row=peerIndex(&view->data,index);
    if (view->bar && !owner) {
        const xui_menubar_item_t *item=xuiMenuBarGetItem(view->bar,row);
        return item ? item->pMenu : NULL;
    }
    const xui_menu_item_t *item=xuiMenuGetItem(previewBranch(view,owner),row);
    return item ? item->pSubmenu : NULL;
}

static int updatePreviewItem(xide_form_menu_view *view,int index)
{
    if (!view->preview_ready) return rebuildPreview(view);
    if (index<0) return XUI_OK;
    const uid_menu_item *item=&view->data.items[index];
    int row=peerIndex(&view->data,index);
    int result;
    if (view->bar && !item->parent) {
        xui_menubar_item_t rows[XUI_MENUBAR_ITEM_CAPACITY];
        int count=xuiMenuBarGetItemCount(view->bar);
        if (row>=count) return rebuildPreview(view);
        for (int i=0;i<count;++i) rows[i]=*xuiMenuBarGetItem(view->bar,i);
        rows[row].sText=item->text;
        rows[row].iValue=item->value;
        rows[row].iMnemonic=item->mnemonic;
        rows[row].iState=item->enabled ? XUI_MENUBAR_ITEM_ENABLED : 0;
        result=xuiMenuBarSetItems(view->bar,rows,count);
    } else {
        xui_widget branch=previewBranch(view,item->parent);
        xui_menu_item_t rows[XUI_MENU_ITEM_CAPACITY];
        int count=xuiMenuGetItemCount(branch);
        if (row>=count) return rebuildPreview(view);
        for (int i=0;i<count;++i) rows[i]=*xuiMenuGetItem(branch,i);
        rows[row].sText=item->text;
        rows[row].sShortcut=item->shortcut;
        rows[row].iType=item->type;
        rows[row].iState=uidMenuState(item);
        rows[row].iValue=item->value;
        rows[row].iIcon=item->icon;
        result=xuiMenuSetItems(branch,rows,count);
    }
    if (result) view->preview_ready=0;
    return result;
}

static void refreshDraft(xide_form_menu_view *view)
{
    if (view->syncing || !xideFormMenuViewIsOpen(view) || !collect(view)) return;
    int index=selectedIndex(view);
    if (index<0) return;
    view->syncing=1;
    int tree=updateTreeCaption(view,&view->data.items[index]);
    (void)xuiWidgetSetEnabled(view->buttons[ADD_CHILD],view->data.items[index].type!=XUI_MENU_ITEM_SEPARATOR);
    view->syncing=0;
    int menu=updatePreviewItem(view,index);
    status(view,tree || menu ? "无法刷新菜单预览。" : "");
}

static void editText(xui_widget widget,const char *text,void *user)
{
    (void)widget;
    (void)text;
    refreshDraft(user);
}

static void editType(xui_widget widget,int index,int value,void *user)
{
    (void)widget;
    (void)index;
    (void)value;
    refreshDraft(user);
}

static void editState(xui_widget widget,int checked,void *user)
{
    (void)widget;
    (void)checked;
    refreshDraft(user);
}

static void preview(xide_form_menu_view *view)
{
    int result=updatePreviewItem(view,selectedIndex(view));
    if (!result && view->root_menu) {
        xui_rect_t button=xuiWidgetGetWorldRect(view->buttons[PREVIEW]);
        result=xuiMenuOpenAt(view->root_menu,view->buttons[PREVIEW],button.fX,button.fY+button.fH);
    }
    if (!result && view->bar) {
        int index=selectedIndex(view);
        while (index>=0 && view->data.items[index].parent)
            index=uidMenuFind(&view->data,view->data.items[index].parent);
        int row=0;
        for (int i=0;i<index;++i) row+=!view->data.items[i].parent;
        const xui_menubar_item_t *item=xuiMenuBarGetItem(view->bar,row);
        if (item && item->pMenu && (item->iState&XUI_MENUBAR_ITEM_ENABLED))
            result=xuiMenuBarOpenItem(view->bar,row);
    }
    if (result) status(view,"无法打开菜单预览。");
}

static int rootIndex(const uid_menu_data *data, int id)
{
    int row=0;
    for (int i=0;i<data->count;++i) {
        if (data->items[i].parent) continue;
        if (data->items[i].id==id) return row;
        ++row;
    }
    return -1;
}

static void apply(xide_form_menu_view *view)
{
    if (!uidAcceptResult(view->model,view->model_id,view->revision)) {
        status(view,"窗体已更新，请重新打开菜单表单。");
        return;
    }
    int changed=view->hover_id!=view->initialHover || view->open_id!=view->initialOpen;
    int result=UID_OK;
    for (int part=0;!result && !changed && part<UID_MENU_PARTS;++part) {
        if (!view->initialParts[part]) continue;
        char *json=NULL;
        result=uidMenuPartWrite(&view->data,part,&json);
        if (!result) changed=strcmp(json,view->initialParts[part])!=0;
        uidFree(json);
    }
    if (!result && changed) result=uidBegin(view->model,"编辑菜单");
    if (!result && changed) {
        result=uidMenuDataSet(view->model,view->node,view->kind,&view->data);
        if (!result) result=uidSetProperty(view->model,view->node,"data.hoverIndex",uidNumber(rootIndex(&view->data,view->hover_id)));
        if (!result && view->kind==UID_MENU_BAR)
            result=uidSetProperty(view->model,view->node,"data.openIndex",uidNumber(rootIndex(&view->data,view->open_id)));
        if (result) (void)uidCancel(view->model);
        else result=uidCommit(view->model);
    }
    if (result) status(view,"无法应用菜单，请检查条目数量和层级。");
    else (void)xideDialogSetOpen(view->window,0);
}

static void removeBranch(uid_menu_data *data, int id)
{
    int remove[UID_MENU_LIMIT]={0};
    for (int i=0;i<data->count;++i)
        for (int j=i;j>=0;j=uidMenuFind(data,data->items[j].parent)) {
            if (data->items[j].id!=id) continue;
            remove[i]=1;
            break;
        }
    int count=0;
    for (int i=0;i<data->count;++i) {
        if (remove[i]) uidMenuItemClear(&data->items[i]);
        else data->items[count++]=data->items[i];
    }
    data->count=count;
}

static void refreshStructure(xide_form_menu_view *view)
{
    show(view);
    if (rebuildPreview(view)!=XUI_OK) status(view,"无法刷新菜单预览。");
}

static void addItem(xide_form_menu_view *view, int parent)
{
    uid_menu_data *data=&view->data;
    int limit=parent || view->kind!=UID_MENU_BAR ? XUI_MENU_ITEM_CAPACITY : XUI_MENUBAR_ITEM_CAPACITY;
    int depth=0,index=uidMenuFind(data,parent);
    for (int i=index;i>=0;i=uidMenuFind(data,data->items[i].parent)) ++depth;
    if (data->count==UID_MENU_LIMIT || uidMenuChildren(data,parent)>=limit || depth>=UID_MENU_DEPTH) {
        status(view,"此菜单已达到条目数量或层级上限。");
        return;
    }
    int title=view->kind==UID_MENU_BAR && !parent;
    char *text=_strdup(title ? "新菜单" : "新命令");
    if (!text) { status(view,"无法新建条目。"); return; }
    int id=1000;
    while (uidMenuFind(data,id)>=0) ++id;
    int part=parent ? UID_MENU_SUBMENUS : UID_MENU_ITEMS;
    if (index>=0) {
        uid_menu_item *owner=&data->items[index];
        if (view->kind==UID_MENU_BAR && !owner->parent) part=UID_MENU_MENUS;
        else if (owner->type!=XUI_MENU_ITEM_SUBMENU) owner->type=XUI_MENU_ITEM_SUBMENU;
    }
    data->items[data->count++]=(uid_menu_item){.id=id,.parent=parent,.part=part,.enabled=1,.text=text,.value=id};
    view->selected=id;
    refreshStructure(view);
}

static void act(xui_widget widget, void *user)
{
    xide_form_menu_view *view=user;
    int index=selectedIndex(view);
    if (widget==view->buttons[CANCEL]) { (void)xideDialogSetOpen(view->window,0); return; }
    if (widget==view->buttons[DELETE] && index>=0) {
        int parent=view->data.items[index].parent;
        removeBranch(&view->data,view->selected);
        view->selected=parent ? parent : view->data.count ? view->data.items[0].id : 0;
        refreshStructure(view);
        return;
    }
    if (!collect(view)) return;
    if (widget==view->buttons[APPLY]) { apply(view); return; }
    if (widget==view->buttons[PREVIEW]) { show(view); preview(view); return; }
    if (widget==view->buttons[ADD_ROOT]) { addItem(view,0); return; }
    if (index<0) return;
    uid_menu_item *item=&view->data.items[index];
    if (widget==view->buttons[ADD_SIBLING]) { addItem(view,item->parent); return; }
    if (widget==view->buttons[ADD_CHILD]) {
        if (item->type!=XUI_MENU_ITEM_SEPARATOR) addItem(view,item->id);
        return;
    }
    int next=sibling(&view->data,index,widget==view->buttons[UP] ? -1 : 1);
    if (next>=0) {
        uid_menu_item moved=*item;
        *item=view->data.items[next];
        view->data.items[next]=moved;
    }
    refreshStructure(view);
}

#define TRY(call) do { int result_=(call); if (result_!=XUI_OK) return result_; } while (0)
static int build(xide_form_menu_view *view)
{
    xui_context context=view->app->context;
    xui_font font=view->app->uiFont;
    TRY(xideDialogCreate(view->app,&view->window,view->kind==UID_MENU_BAR ? "编辑菜单栏" : "编辑弹出菜单",730,760,14));
    TRY(xideDialogSetChange(view->window,dialogChanged,view));
    TRY(xideDialogFormBegin(view->window,480,490));
    TRY(xuiTreeViewCreate(context,&view->tree,NULL));
    if (font) TRY(xuiTreeViewSetFont(view->tree,font));
    TRY(xuiWidgetSetAccessibleName(view->tree,"菜单层级"));
    TRY(xuiTreeViewSetSelect(view->tree,selectRow,view));
    TRY(xideDialogFormBlock(view->window,view->tree,174,1));
    const char *labels[]={"添加顶层","添加同级","添加子项","删除分支","上移","下移","试用菜单","取消","应用"};
    for (int i=0;i<ACTIONS;++i) {
        xui_button_desc_t desc={.iSize=sizeof(desc),.pFont=font,.sText=labels[i]};
        TRY(xuiButtonCreate(context,&view->buttons[i],&desc));
        TRY(xuiButtonSetClick(view->buttons[i],act,view));
    }
    TRY(xideDialogFormRow(view->window,view->buttons,4,30,0));
    TRY(xideDialogFormRow(view->window,view->buttons+UP,3,30,0));
    if (view->kind==UID_MENU_BAR) {
        xui_menubar_desc_t desc={.iSize=sizeof(desc),.pFont=font};
        TRY(xuiMenuBarCreate(context,&view->bar,&desc));
        TRY(xuiWidgetSetAccessibleName(view->bar,"菜单栏预览"));
        TRY(xideDialogFormBlock(view->window,view->bar,32,1));
    }
    xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=font};
    TRY(xuiComboBoxCreate(context,&view->type,&combo));
    TRY(xuiComboBoxSetItems(view->type,(const char **)types,5));
    TRY(xuiWidgetSetAccessibleName(view->type,"菜单条目类型"));
    TRY(xuiComboBoxSetSelect(view->type,editType,view));
    TRY(xideDialogFormField(view->window,"条目类型",view->type,NULL,NULL));
    for (int i=0;i<FIELDS;++i) {
        if (i==MNEMONIC && view->kind!=UID_MENU_BAR) continue;
        xui_input_desc_t input={.iSize=sizeof(input),.pFont=font,
            .sPlaceholder=i==MNEMONIC ? "例如 F，留空时自动读取标题里的 &" : i==ICON ? "0 表示无图标" : NULL};
        TRY(xuiInputCreate(context,&view->inputs[i],&input));
        TRY(xuiWidgetSetAccessibleName(view->inputs[i],fields[i]));
        TRY(xuiInputSetChange(view->inputs[i],editText,view));
        TRY(xideDialogFormField(view->window,fields[i],view->inputs[i],NULL,NULL));
    }
    const char *checks[]={"启用","勾选","默认命令","危险操作"};
    for (int i=0;i<CHECKS;++i) {
        xui_checkbox_desc_t desc={.iSize=sizeof(desc),.pFont=font,.sText=checks[i],.bUseBuiltinAtlas=1};
        TRY(xuiCheckBoxCreate(context,&view->checks[i],&desc));
        TRY(xuiCheckBoxSetChange(view->checks[i],editState,view));
    }
    TRY(xideDialogFormRow(view->window,view->checks,CHECKS,28,0));
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=font,.sText=""};
    TRY(xuiLabelCreate(context,&view->status,&label));
    TRY(xideDialogFormBlock(view->window,view->status,22,0));
    TRY(xideDialogFormActions(view->window,view->buttons+CANCEL,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

int xideFormMenuViewOpen(xide_form_menu_view **owner, xide_app *app, uid_document *model,
                         uid_id node, int kind, int part, const char *path, xui_widget focus, int item)
{
    xide_form_menu_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        view->kind=kind;
        if (build(view)!=XUI_OK) { xideFormMenuViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormMenuViewIsOpen(view)) return UID_BUSY;
    clearPreview(view);
    uidMenuDataClear(&view->data);
    int result=uidMenuDataGet(model,node,kind,&view->data);
    if (result) return result;
    char *directory=xidePathDirectory(path);
    if (!directory) return UID_ERROR;
    free(view->directory);
    view->directory=directory;
    view->model=model;
    view->node=node;
    view->model_id=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    view->selected=uidMenuFind(&view->data,item)>=0 ? item : 0;
    view->hover_id=view->open_id=0;
    uid_value hover={0}, open={.number=-1};
    (void)uidGetProperty(model,node,"data.hoverIndex",&hover);
    if (kind==UID_MENU_BAR) (void)uidGetProperty(model,node,"data.openIndex",&open);
    int root=0;
    for (int i=0;i<view->data.count;++i) {
        const uid_menu_item *item=&view->data.items[i];
        if (!view->selected && item->part==part) view->selected=item->id;
        if (item->parent) continue;
        if (root==(int)hover.number) view->hover_id=item->id;
        if (root==(int)open.number) view->open_id=item->id;
        ++root;
    }
    if (!view->selected && view->data.count) view->selected=view->data.items[0].id;
    for (int part=0;part<UID_MENU_PARTS;++part) {
        uidFree(view->initialParts[part]);
        view->initialParts[part]=NULL;
        if (part==UID_MENU_MENUS && kind!=UID_MENU_BAR) continue;
        result=uidMenuPartWrite(&view->data,part,&view->initialParts[part]);
        if (result) return result;
    }
    view->initialHover=view->hover_id;
    view->initialOpen=view->open_id;
    refreshStructure(view);
    (void)xideDialogSetFocusRestore(view->window,focus);
    return xideDialogSetOpen(view->window,1)==XUI_OK ? UID_OK : UID_ERROR;
}

int xideFormMenuViewIsOpen(const xide_form_menu_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

static void destroyUnattached(const xui_widget *widgets, size_t count)
{
    for (size_t i=0;i<count;++i)
        if (widgets[i] && !xuiWidgetGetParent(widgets[i])) (void)xuiWidgetDestroy(widgets[i]);
}

void xideFormMenuViewDestroy(xide_form_menu_view *view)
{
    if (!view) return;
    clearPreview(view);
    if (view->window) (void)xideDialogSetChange(view->window,NULL,NULL);
    const xui_widget widgets[]={view->tree,view->bar,view->type,view->status};
    destroyUnattached(widgets,sizeof(widgets)/sizeof(*widgets));
    destroyUnattached(view->inputs,FIELDS);
    destroyUnattached(view->checks,CHECKS);
    destroyUnattached(view->buttons,ACTIONS);
    if (view->window) xideDialogDestroy(view->window);
    uidMenuDataClear(&view->data);
    free(view->directory);
    for (int part=0;part<UID_MENU_PARTS;++part) uidFree(view->initialParts[part]);
    free(view);
}
