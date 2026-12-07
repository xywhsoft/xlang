#include "ui/form_tree_view.h"
#include "ui/dialog.h"
#include "designer/uid/uidesign_xui.h"
#include "designer/uid/uid_cascader.h"
#include <errno.h>
#include <limits.h>
#include "services/ui_font.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ADD_SIBLING, ADD_CHILD, DELETE, UP, DOWN, OUTDENT, INDENT, CANCEL, APPLY, ACTIONS };
enum { EXPANDED, ENABLED, ICON, CHECKBOX, CHECKED, INITIAL, FIELDS };

struct xide_form_tree_view {
    xide_app* app;
    uid_document* model;
    uid_id node;
    uint64_t modelId, revision;
    uid_tree_items tree;
    char* initialItems;
    int initialNode;
    int selected, initial, cascader, syncing;
    xui_widget window, status, list, details, title, text, valueLabel, value, preview, flags[FIELDS], buttons[ACTIONS];
};

static void status(xide_form_tree_view* view, const char* text)
{
    (void)xuiLabelSetText(view->status,text);
    xgeRenderRequest();
}

static int sibling(const uid_tree_items* tree, int index, int direction)
{
    for (int i=index+direction; i>=0 && i<tree->count; i+=direction)
        if (tree->items[i].parent==tree->items[index].parent) return i;
    return -1;
}

static int canChooseInitial(const xide_form_tree_view* view,int id)
{
    if (view->cascader)
        return uidCascaderPath(&view->tree,id,xuiCascaderGetSelectAnyLevel(view->preview),
                               (int[XUI_CASCADER_PATH_CAPACITY]){0})>0;
    int index=uidTreeFind(&view->tree,id);
    return index>=0 && view->tree.items[index].enabled;
}

static void clearUnreachableInitial(xide_form_tree_view* view)
{
    int valid=view->cascader ? canChooseInitial(view,view->initial) : uidTreeInitialVisible(&view->tree,view->initial);
    if (!valid) view->initial=-1;
}

static int flagChecked(const xide_form_tree_view* view,const uid_tree_item* item,int flag)
{
    const int checked[FIELDS]={item->expanded,item->enabled,item->icon,item->checkbox,
        view->cascader ? item->leaf : item->checked, item->id>=0 && item->id==view->initial};
    return checked[flag];
}

static int collect(xide_form_tree_view* view)
{
    int index=uidTreeFind(&view->tree,view->selected);
    if (index<0) return 1;
    uid_tree_item* item=&view->tree.items[index];
    uid_tree_item previous=*item;
    const char* text=xuiTextEditGetText(view->text);
    if (!text || strlen(text)>UID_MAX_TEXT) {
        status(view,"节点文字过长，请缩短后重试。");
        return 0;
    }
    if (view->cascader) {
        const char* number=xuiTextEditGetText(view->value);
        char *end=NULL;
        errno=0;
        long value=number ? strtol(number,&end,10) : 0;
        if (!number || end==number || *end || errno || value<INT_MIN || value>INT_MAX) {
            status(view,"请输入 32 位整数作为节点值。");
            return 0;
        }
        item->value=(int)value;
        item->leaf=xuiCheckBoxGetChecked(view->flags[CHECKED]);
        item->enabled=xuiCheckBoxGetChecked(view->flags[ENABLED]);
        int valid=uidCascaderItemsValid(&view->tree);
        if (valid) {
            *item=previous;
            status(view,valid==UID_CONFLICT ? "同一层级的节点值必须唯一。" :
                "含有子节点的选项不能设为叶节点。");
            return 0;
        }
    } else {
        item->expanded=xuiCheckBoxGetChecked(view->flags[EXPANDED]);
        item->enabled=xuiCheckBoxGetChecked(view->flags[ENABLED]);
        item->icon=xuiCheckBoxGetChecked(view->flags[ICON]);
        item->checkbox=xuiCheckBoxGetChecked(view->flags[CHECKBOX]);
        item->checked=xuiCheckBoxGetChecked(view->flags[CHECKED]);
    }
    int checked=xuiCheckBoxGetChecked(view->flags[INITIAL]);
    int newInitial=checked && view->initial!=item->id;
    if (newInitial && !canChooseInitial(view,item->id)) {
        *item=previous;
        status(view,view->cascader ? "请选择启用且可选的节点作为初始路径。" : "请启用节点后再设为初始选中。");
        return 0;
    }
    if (strcmp(item->text,text)) {
        char* copy=_strdup(text);
        if (!copy) { *item=previous; status(view,"无法保存节点文字。"); return 0; }
        free(item->text);
        item->text=copy;
    }
    if (newInitial) {
        view->initial=item->id;
        if (!view->cascader) {
            for (int parent=uidTreeFind(&view->tree,item->parent);parent>=0;
                 parent=uidTreeFind(&view->tree,view->tree.items[parent].parent)) view->tree.items[parent].expanded=1;
        }
    } else if (!checked && view->initial==item->id) view->initial=-1;
    clearUnreachableInitial(view);
    return 1;
}

static int refreshOutline(xide_form_tree_view* view, int keepNavigation)
{
    uid_tree_items navigation=view->tree;
    int selected=uidTreeFind(&navigation,view->selected);
    for (int i=0; i<navigation.count; ++i) {
        uid_tree_item* item=&navigation.items[i];
        if (keepNavigation && xuiTreeViewFindNode(view->list,item->id)>=0)
            item->expanded=xuiTreeViewGetNodeExpanded(view->list,item->id);
        if (selected>=0 && uidTreeIsDescendant(&navigation,selected,item->id)) item->expanded=1;
        item->enabled=1;
        item->checkbox=0;
        if (!*item->text) item->text="（空白）";
    }
    float scroll=keepNavigation ? xuiTreeViewGetScroll(view->list) : 0;
    int result=uidXuiSetTreeItems(view->list,&navigation);
    if (result != XUI_OK) return result;
    (void)xuiTreeViewSetSelected(view->list,view->selected);
    (void)xuiTreeViewSetScroll(view->list,scroll);
    return XUI_OK;
}

static int render(xide_form_tree_view* view, int keepNavigation)
{
    clearUnreachableInitial(view);
    view->syncing=1;
    int result=refreshOutline(view,keepNavigation);
    if (result) {
        view->syncing=0;
        return result;
    }
    int selected=uidTreeFind(&view->tree,view->selected);
    if (selected>=0) (void)xuiTreeViewEnsureVisible(view->list,view->selected);

    const uid_tree_item empty={.id=-1,.parent=-1,.text=""};
    const uid_tree_item* item=selected>=0 ? &view->tree.items[selected] : &empty;
    char title[60]="节点属性";
    if (view->cascader) snprintf(title,sizeof(title),"节点文字");
    else if (selected>=0) snprintf(title,sizeof(title),"节点属性 · ID %d",item->id);
    (void)xuiLabelSetText(view->title,title);
    (void)xuiTextEditSetText(view->text,item->text);
    (void)xuiWidgetSetEnabled(view->text,selected>=0);
    for (int i=0; i<FIELDS; ++i) {
        if (!view->flags[i]) continue;
        (void)xuiCheckBoxSetChecked(view->flags[i],flagChecked(view,item,i));
        (void)xuiWidgetSetEnabled(view->flags[i],selected>=0 &&
            (i!=INITIAL || canChooseInitial(view,item->id)) &&
            (!view->cascader || i!=CHECKED || !uidTreeHasChildren(&view->tree,item->id)));
    }
    if (view->cascader) {
        char number[32];
        snprintf(number,sizeof(number),"%d",item->value);
        (void)xuiTextEditSetText(view->value,selected>=0 ? number : "");
        (void)xuiWidgetSetEnabled(view->value,selected>=0);
        result=uidCascaderPopulate(view->preview,&view->tree,view->initial);
    }
    view->syncing=0;
    if (result) return result;
    int room=view->tree.count<(view->cascader ? XUI_CASCADER_ITEM_CAPACITY : UID_MAX_TREE_ITEMS);
    int preceding=selected>=0 ? sibling(&view->tree,selected,-1) : -1;
    const int available[]={room,room && selected>=0 && (!view->cascader ||
        uidTreeDepth(&view->tree,selected)<XUI_CASCADER_PATH_CAPACITY-1),selected>=0,preceding>=0,
        selected>=0 && sibling(&view->tree,selected,1)>=0,item->parent>=0,preceding>=0};
    for (int i=0; i<CANCEL; ++i) (void)xuiWidgetSetEnabled(view->buttons[i],available[i]);
    xgeRenderRequest();
    return XUI_OK;
}

static void editNodeFields(xui_widget widget,const char *text,void *user)
{
    (void)widget;
    (void)text;
    xide_form_tree_view *view=user;
    if (view->syncing || !xideFormTreeViewIsOpen(view) || view->selected<0 || !collect(view)) return;
    view->syncing=1;
    int result=refreshOutline(view,1);
    if (!result && view->cascader) result=uidCascaderPopulate(view->preview,&view->tree,view->initial);
    view->syncing=0;
    status(view,result ? "无法刷新树节点。" : "");
}

static void changeFlag(xui_widget widget,int checked,void* user)
{
    (void)checked;
    xide_form_tree_view* view=user;
    if (view->syncing || !xideFormTreeViewIsOpen(view)) return;
    int selected=uidTreeFind(&view->tree,view->selected);
    if (selected<0) return;
    int initial=view->initial;
    if (collect(view)) {
        status(view,widget!=view->flags[INITIAL] && initial>=0 && view->initial<0 ? "初始选项已不可选，已清空。" : "");
        if (render(view,1)!=XUI_OK) status(view,"无法刷新树节点。");
    } else {
        view->syncing=1;
        for (int i=0;i<FIELDS;++i)
            if (view->flags[i]==widget) (void)xuiCheckBoxSetChecked(widget,flagChecked(view,&view->tree.items[selected],i));
        view->syncing=0;
    }
}

static void selectItem(xui_widget widget, int id, void* user)
{
    xide_form_tree_view* view=user;
    if (view->syncing || id==view->selected || uidTreeFind(&view->tree,id)<0) return;
    if (collect(view)) {
        view->selected=id;
        status(view,"");
        if (render(view,1)!=XUI_OK) status(view,"无法刷新树节点。");
    } else {
        (void)xuiTreeViewSetSelected(widget,view->selected);
    }
}

static void choosePath(xui_widget widget,int leaf,const int *path,int depth,void *user)
{
    (void)widget;
    (void)path;
    (void)depth;
    xide_form_tree_view *view=user;
    if (view->syncing || !xideFormTreeViewIsOpen(view) || leaf>=view->tree.count) return;
    if (!collect(view)) {
        view->syncing=1;
        (void)uidCascaderPopulate(view->preview,&view->tree,view->initial);
        view->syncing=0;
        return;
    }
    view->initial=leaf>=0 ? view->tree.items[leaf].id : -1;
    if (leaf>=0) view->selected=view->initial;
    status(view,"");
    if (render(view,1)!=XUI_OK) status(view,"无法刷新初始路径。");
}

static int moveItem(xide_form_tree_view *view,int id,int parent,int before)
{
    uid_tree_items copy=view->tree;
    int index=uidTreeFind(&copy,parent);
    if (view->cascader && index>=0) copy.items[index].leaf=0;
    int result=uidTreeMoveItem(&copy,id,parent,before);
    if (!result && view->cascader) result=uidCascaderItemsValid(&copy);
    if (!result) view->tree=copy;
    return result;
}

static int editTree(xide_form_tree_view* view, int action)
{
    uid_tree_items* tree=&view->tree;
    int index=uidTreeFind(tree,view->selected);
    int parent=index>=0 ? tree->items[index].parent : -1;
    int next=index>=0 ? sibling(tree,index,1) : -1;
    if (action==ADD_CHILD || action==ADD_SIBLING) {
        if (tree->count==(view->cascader ? XUI_CASCADER_ITEM_CAPACITY : UID_MAX_TREE_ITEMS) ||
            (action==ADD_CHILD && index<0)) return UID_LIMIT;
        int id=1;
        while (uidTreeFind(tree,id)>=0) ++id;
        char* text=_strdup("新节点");
        if (!text) return UID_ERROR;
        int target=action==ADD_CHILD ? view->selected : parent;
        int value=id;
        if (view->cascader) {
            for (int i=0; i<tree->count; ++i) {
                if (tree->items[i].parent!=target || tree->items[i].value!=value) continue;
                ++value;
                i=-1;
            }
        }
        tree->items[tree->count++]=(uid_tree_item){.id=id,.parent=-1,.expanded=1,.enabled=1,.icon=1,.text=text,.value=value};
        int result=moveItem(view,id,target,action==ADD_SIBLING && next>=0 ? tree->items[next].id : -1);
        if (result==UID_OK) view->selected=id;
        else { --tree->count; free(text); }
        return result;
    }
    if (index<0) return UID_INVALID;
    if (action==DELETE) {
        int end=index+1;
        while (end<tree->count && uidTreeIsDescendant(tree,end,view->selected)) ++end;
        int previous=sibling(tree,index,-1);
        view->selected=parent>=0 ? parent : end<tree->count ? tree->items[end].id :
                       previous>=0 ? tree->items[previous].id : -1;
        for (int i=index; i<end; ++i) {
            if (view->initial==tree->items[i].id) view->initial=-1;
            free(tree->items[i].text);
        }
        memmove(tree->items+index,tree->items+end,(size_t)(tree->count-end)*sizeof(tree->items[0]));
        tree->count-=end-index;
        return UID_OK;
    }
    int before=-1;
    if (action==UP || action==INDENT) {
        int previous=sibling(tree,index,-1);
        if (previous<0) return UID_INVALID;
        if (action==UP) before=tree->items[previous].id;
        else parent=tree->items[previous].id;
    } else if (action==DOWN) {
        if (next<0) return UID_INVALID;
        int after=sibling(tree,next,1);
        if (after>=0) before=tree->items[after].id;
    } else if (action==OUTDENT) {
        int parentIndex=uidTreeFind(tree,parent);
        if (parentIndex<0) return UID_INVALID;
        parent=tree->items[parentIndex].parent;
        int after=sibling(tree,parentIndex,1);
        if (after>=0) before=tree->items[after].id;
    }
    return moveItem(view,view->selected,parent,before);
}

static void handleAction(xui_widget widget, void* user)
{
    xide_form_tree_view* view=user;
    int action=0;
    while (action<ACTIONS && widget!=view->buttons[action]) ++action;
    if (action==ACTIONS) return;
    if (action==CANCEL) { (void)xideDialogSetOpen(view->window,0); return; }
    if (!collect(view)) return;
    if (action!=APPLY) {
        int result=editTree(view,action);
        if (result!=UID_OK || render(view,1)!=XUI_OK) {
            status(view,view->cascader && result==UID_CONFLICT ? "目标层级已有相同节点值，请先修改该值。" :
                view->cascader && result==UID_LIMIT ? "最多支持 128 个选项和 8 层路径。" : "无法修改树节点。");
        } else {
            status(view,"");
            if (action==ADD_SIBLING || action==ADD_CHILD) (void)xuiSetFocusWidget(view->app->context,view->text);
        }
        return;
    }
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        status(view,"窗体已更新，请重新打开树节点编辑器。");
        return;
    }
    char* json=NULL;
    int result=view->cascader ? uidCascaderItemsWrite(&view->tree,&json) : uidTreeItemsWrite(&view->tree,&json);
    if (result==UID_OK && (view->initial!=view->initialNode || strcmp(json,view->initialItems))) {
        uid_change changes[]={{view->node,view->cascader ? "data.items" : "nodes",uidArray(json)},
                              {view->node,view->cascader ? "data.selectedPath" : "data.selected",uidNumber(view->initial)}};
        result=uidSetProperties(view->model,changes,2);
    }
    uidFree(json);
    if (result==UID_OK) (void)xideDialogSetOpen(view->window,0);
    else status(view,"无法应用树节点。请检查节点数量或文字长度。");
}

static int createView(xide_form_tree_view* view, xide_app* app)
{
    int result=xideDialogCreate(app,&view->window,view->cascader ? "编辑级联选项" : "编辑树节点",780,494,16);
    if (!result) result=xideDialogFormBegin(view->window,695,430);
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=app->uiFont,.sText=""};
    if (!result) result=xuiLabelCreate(app->context,&view->status,&label);
    if (!result) result=xideDialogFormBlock(view->window,view->status,23,0);
    if (!result && view->cascader) {
        const xui_cascader_desc_t desc={.iSize=sizeof(desc),.pFont=app->uiFont};
        result=xuiCascaderCreate(app->context,&view->preview,&desc);
        if (!result) result=xuiWidgetSetAccessibleName(view->preview,"试选初始路径");
        if (!result) result=xuiCascaderSetChange(view->preview,choosePath,view);
        if (!result) result=xideDialogFormField(view->window,"试选初始路径",view->preview,NULL,NULL);
    }
    if (!result) result=xuiTreeViewCreate(app->context,&view->list,NULL);
    if (!result && app->uiFont) result=xuiTreeViewSetFont(view->list,app->uiFont);
    if (!result) result=xuiWidgetSetAccessibleName(view->list,"树节点");
    if (!result) result=xuiTreeViewSetSelect(view->list,selectItem,view);
    if (!result) result=xuiWidgetCreate(app->context,&view->details);
    if (!result) result=xuiWidgetSetLayoutType(view->details,XUI_LAYOUT_COLUMN);
    if (!result) result=xuiLabelCreate(app->context,&view->title,&label);
    xui_text_edit_desc_t input={.iSize=sizeof(input),.pFont=app->uiFont,.iMaxLength=UID_MAX_TEXT};
    if (!result) result=xuiTextEditCreate(app->context,&view->text,&input);
    if (!result) result=xuiWidgetSetAccessibleName(view->text,"节点文字");
    if (!result) result=xuiTextEditSetChange(view->text,editNodeFields,view);
    if (!result && view->cascader) {
        label.sText="节点值";
        result=xuiLabelCreate(app->context,&view->valueLabel,&label);
    }
    if (!result && view->cascader) result=xuiTextEditCreate(app->context,&view->value,&input);
    if (!result && view->cascader) result=xuiWidgetSetAccessibleName(view->value,"节点值");
    if (!result && view->cascader) result=xuiTextEditSetChange(view->value,editNodeFields,view);
    const char* const labels[FIELDS]={"初始展开","启用节点","显示图标","显示复选框","初始勾选","初始选中"};
    for (int i=0; !result && i<FIELDS; ++i) {
        if (view->cascader && i!=ENABLED && i!=CHECKED && i!=INITIAL) continue;
        const char *caption=view->cascader && i==CHECKED ? "标记为叶节点" :
            view->cascader && i==INITIAL ? "设为初始路径" : labels[i];
        xui_checkbox_desc_t check={.iSize=sizeof(check),.pFont=app->uiFont,.sText=caption,
                                   .fIndicatorSize=16,.fGap=8,.bUseBuiltinAtlas=1};
        result=xuiCheckBoxCreate(app->context,&view->flags[i],&check);
        if (!result) result=xuiCheckBoxSetChange(view->flags[i],changeFlag,view);
        if (!result && view->cascader) result=xuiWidgetSetAccessibleName(view->flags[i],caption);
    }
    xui_widget fields[]={view->title,view->text,view->valueLabel,view->value,view->flags[0],view->flags[1],view->flags[2],
                         view->flags[3],view->flags[4],view->flags[5]};
    for (unsigned i=0; !result && i<sizeof(fields)/sizeof(*fields); ++i) {
        if (!fields[i]) continue;
        result=xuiWidgetSetSizeMode(fields[i],XUI_SIZE_FILL,XUI_SIZE_FIXED);
        if (!result) result=xuiWidgetSetPreferredSize(fields[i],(xui_vec2_t){0,xideUiHeight(app,i==1 ? 58 : 28)});
        if (!result) result=xuiWidgetAddChild(view->details,fields[i]);
    }
    xui_widget panes[]={view->list,view->details};
    if (!result) result=xideDialogFormRow(view->window,panes,2,view->cascader ? 228 : 266,1);
    const char* const captions[ACTIONS]={"添加同级","添加子节点","删除子树","上移","下移","升一级","降一级","取消","应用"};
    for (int i=0; !result && i<ACTIONS; ++i) {
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=app->uiFont,.sText=captions[i]};
        result=xuiButtonCreate(app->context,&view->buttons[i],&button);
        if (!result) result=xuiButtonSetClick(view->buttons[i],handleAction,view);
    }
    if (!result) result=xideDialogFormRow(view->window,view->buttons,UP,31,0);
    if (!result) result=xideDialogFormRow(view->window,view->buttons+UP,CANCEL-UP,31,0);
    if (!result) result=xideDialogFormActions(view->window,view->buttons+CANCEL,2);
    if (!result) result=xideDialogFormEnd(view->window);
    return result;
}

static int openTreeView(xide_form_tree_view** owner,xide_app* app,uid_document* model,uid_id node,xui_widget focus,int cascader,int initialMember)
{
    xide_form_tree_view* view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        view->cascader=cascader;
        if (createView(view,app)!=XUI_OK) { xideFormTreeViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormTreeViewIsOpen(view)) return UID_BUSY;
    uid_value nodes, initial;
    if (uidGetProperty(model,node,cascader ? "data.items" : "nodes",&nodes)!=UID_OK ||
        uidGetProperty(model,node,cascader ? "data.selectedPath" : "data.selected",&initial)!=UID_OK) return UID_INVALID;
    uidTreeItemsClear(&view->tree);
    int result=cascader ? uidCascaderItemsRead(nodes.text,&view->tree) : uidTreeItemsRead(nodes.text,&view->tree);
    if (result!=UID_OK) return result;
    view->model=model;
    view->node=node;
    view->modelId=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    view->initial=(int)initial.number;
    int requested=uidTreeFind(&view->tree,initialMember)>=0;
    int selected=requested ? initialMember : view->initial;
    view->selected=uidTreeFind(&view->tree,selected)>=0 ? selected :
        view->tree.count ? view->tree.items[0].id : -1;
    if (cascader && uidCascaderStyle(view->preview,model,node,1,0)!=XUI_OK) return UID_ERROR;
    if (render(view,0)!=XUI_OK) return UID_ERROR;
    uidFree(view->initialItems);
    view->initialItems=NULL;
    result=cascader ? uidCascaderItemsWrite(&view->tree,&view->initialItems) : uidTreeItemsWrite(&view->tree,&view->initialItems);
    if (result!=UID_OK) return result;
    view->initialNode=view->initial;
    status(view,view->tree.count ? "" : "添加同级节点可创建第一项。");
    (void)xideDialogSetFocusRestore(view->window,focus);
    if (xideDialogSetOpen(view->window,1)!=XUI_OK) return UID_ERROR;
    if (requested) (void)xuiSetFocusWidget(app->context,view->text);
    return UID_OK;
}

int xideFormTreeViewOpen(xide_form_tree_view** owner,xide_app* app,uid_document* model,uid_id node,xui_widget focus,int initialMember)
{
    return openTreeView(owner,app,model,node,focus,0,initialMember);
}

int xideFormCascaderViewOpen(xide_form_tree_view** owner,xide_app* app,uid_document* model,uid_id node,xui_widget focus)
{
    return openTreeView(owner,app,model,node,focus,1,-1);
}

int xideFormTreeViewIsOpen(const xide_form_tree_view* view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormTreeViewDestroy(xide_form_tree_view* view)
{
    if (!view) return;
    xui_widget controls[]={view->list,view->title,view->text,view->valueLabel,view->value,view->preview,view->status,view->details};
    for (int i=0; i<ACTIONS; ++i)
        if (view->buttons[i] && !xuiWidgetGetParent(view->buttons[i])) (void)xuiWidgetDestroy(view->buttons[i]);
    for (int i=0; i<FIELDS; ++i)
        if (view->flags[i] && !xuiWidgetGetParent(view->flags[i])) (void)xuiWidgetDestroy(view->flags[i]);
    for (unsigned i=0; i<sizeof(controls)/sizeof(*controls); ++i)
        if (controls[i] && !xuiWidgetGetParent(controls[i])) (void)xuiWidgetDestroy(controls[i]);
    if (view->window) xideDialogDestroy(view->window);
    uidTreeItemsClear(&view->tree);
    uidFree(view->initialItems);
    free(view);
}
