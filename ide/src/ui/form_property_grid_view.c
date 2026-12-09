#include "ui/form_property_grid_view.h"
#include "designer/uid/uid_common.h"
#include "designer/uid/uid_property_grid.h"
#include "platform/path.h"
#include "services/ui_font.h"
#include "ui/dialog.h"
#include "ui/form_asset_view.h"
#include "ui/form_table_editors_view.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PROPERTY_NODE=1000 };
enum { ADD_GROUP, ADD_ITEM, REMOVE, UP, DOWN, CONFIGURE, SELECT, CLEAR_SELECTION, CANCEL, APPLY, ACTION_COUNT };

struct xide_form_property_grid_view {
    xide_app *app;
    uid_document *doc;
    uid_id node;
    uint64_t documentId,revision;
    uid_grid_data *data;
    char *initialProperties,*directory;
    int initialSelection;
    uid_grid_layout layout;
    int category,item,initial,syncing;
    xide_form_asset_view *asset;
    int assetItem,assetDefault;
    xide_form_table_editors_view *valueEditor;
    xui_widget window,preview,tree,detail,status,type,side,propertyHeader,actions[ACTION_COUNT];
};

static const struct { const char *id,*label; int flag; } states[]={
    {"readonly","只读",XUI_PROPERTY_FLAG_READONLY},{"disabled","禁用",XUI_PROPERTY_FLAG_DISABLED},
    {"dirty","标记为已修改",XUI_PROPERTY_FLAG_DIRTY},{"invalid","标记为无效",XUI_PROPERTY_FLAG_INVALID},
    {"hidden","运行时隐藏",XUI_PROPERTY_FLAG_HIDDEN}
};

static uid_grid_property *currentProperty(xide_form_property_grid_view *view)
{
    return view->item>=0 ? &view->data->properties[view->item] : NULL;
}

static uid_grid_category *currentCategory(xide_form_property_grid_view *view)
{
    return view->category>=0 ? &view->data->categories[view->category] : NULL;
}

static void status(xide_form_property_grid_view *view,const char *text)
{
    (void)xuiLabelSetText(view->status,text);
    xgeRenderRequest();
}

static int endEdit(xui_widget widget)
{
    return !xuiPropertyGridIsEditing(widget) || xuiPropertyGridEndEdit(widget,1)>0;
}

static int addField(xui_widget grid,int group,const char *id,const char *name,const char *value,int type)
{
    const xui_property_desc_t desc={.sId=id,.sName=name,.sValue=value,.sDefaultValue=value,.iType=type};
    return xuiPropertyGridAddProperty(grid,group,&desc);
}

static int validInteger(const uid_table_editor_numbers *rule,const char *text)
{
    int64_t value;
    return uidCommonParseInteger(text,INT_MIN,INT_MAX,&value) &&
        (!(rule->present & UID_EDIT_MIN) || value>=rule->minimum) &&
        (!(rule->present & UID_EDIT_MAX) || value<=rule->maximum);
}

static int assetType(int type)
{
    return type==XUI_TABLE_CELL_TYPE_FILE || type==XUI_TABLE_CELL_TYPE_IMAGE;
}

static int editAsset(xui_widget,int,const char *,xui_rect_t,void *);

static int detailValueType(const uid_grid_property *p)
{
    int type=uidGridNativeType(p->type);
    if (type==XUI_TABLE_CELL_TYPE_INT) {
        const uid_table_editor_numbers *rule=&p->editor.numbers;
        double minimum=rule->present & UID_EDIT_MIN ? rule->minimum : INT_MIN;
        double maximum=rule->present & UID_EDIT_MAX ? rule->maximum : INT_MAX;
        if (minimum==maximum || (*p->value && !validInteger(rule,p->value)) ||
            (*p->initial && !validInteger(rule,p->initial))) return XUI_TABLE_CELL_TYPE_TEXT;
        return uidCommonIntegerEditor(minimum,maximum);
    }
    if ((type>=XUI_TABLE_CELL_TYPE_PICKER && !assetType(type)) || (type==XUI_TABLE_CELL_TYPE_ENUM && !p->editor.choice_count))
        return XUI_TABLE_CELL_TYPE_TEXT;
    return type;
}

static int fillDetails(xide_form_property_grid_view *view)
{
    xui_widget grid=view->detail;
    int result=xuiPropertyGridClear(grid);
    if (result || view->category<0) return result;
    uid_grid_category *category=currentCategory(view);
    uid_grid_property *p=currentProperty(view);
    int info=xuiPropertyGridAddCategory(grid,"identity",p ? "属性" : "分类",1);
    if (info<0) return info;
    if (addField(grid,info,"name",p ? "属性名称" : "分类名称",p ? p->name : category->name,XUI_TABLE_CELL_TYPE_TEXT)<0 ||
        addField(grid,info,"id",p ? "属性 ID" : "分类 ID",p ? p->id : category->id,XUI_TABLE_CELL_TYPE_TEXT)<0) return XUI_ERROR;
    if (!p)
        return addField(grid,info,"expanded","初始展开",category->expanded ? "true" : "false",XUI_TABLE_CELL_TYPE_BOOL)<0 ? XUI_ERROR : XUI_OK;
    if (addField(grid,info,"description","说明",p->description,XUI_TABLE_CELL_TYPE_TEXTAREA)<0) return XUI_ERROR;
    xui_combobox_item_t groups[XUI_PROPERTY_GRID_CATEGORY_CAPACITY];
    for (int i=0;i<view->data->category_count;++i)
        groups[i]=(xui_combobox_item_t){.sText=view->data->categories[i].name,.iValue=i,.bEnabled=1};
    char groupValue[24];
    snprintf(groupValue,sizeof(groupValue),"%d",p->category);
    int groupChoice=addField(grid,info,"category","所属分类",groupValue,XUI_TABLE_CELL_TYPE_ENUM);
    if (groupChoice<0) return groupChoice;
    xui_table_grid_editor_config_t choose={.iPrecision=-1,.iEnumSelected=p->category,
        .bEnumUseValue=1,.iEnumSelectedValue=p->category,.arrEnumItemData=groups,.iEnumItemCount=view->data->category_count};
    result=xuiPropertyGridSetEditorConfig(grid,groupChoice,&choose);
    if (result) return result;
    int native=detailValueType(p);
    int value=addField(grid,info,"value","初始值",p->value,native);
    int initial=addField(grid,info,"default","重置默认值",p->initial,native);
    if (value<0 || initial<0) return XUI_ERROR;
    xui_combobox_item_t options[UID_MAX_TABLE_EDITOR_ITEMS];
    xui_table_grid_editor_config_t config;
    int configured=uidGridEditorConfig(p,&config,options);
    if (native==XUI_TABLE_CELL_TYPE_COLOR) {
        /* The designer edits stored RGBA values independently of the runtime picker. */
        config.bAlphaEnabled=1;
        configured=1;
    }
    if (configured && native==uidGridNativeType(p->type)) {
        config.iEnumSelected=-1;
        config.iEnumSelectedValue=0;
        result=xuiPropertyGridSetEditorConfig(grid,value,&config);
        if (!result) result=xuiPropertyGridSetEditorConfig(grid,initial,&config);
        if (result) return result;
    }
    if (assetType(native)) {
        result=xuiPropertyGridSetAction(grid,value,editAsset,view);
        if (!result) result=xuiPropertyGridSetAction(grid,initial,editAsset,view);
        if (result) return result;
    }
    int flags=xuiPropertyGridAddCategory(grid,"states","状态",1);
    if (flags<0) return flags;
    for (size_t i=0;i<sizeof(states)/sizeof(*states);++i)
        if (addField(grid,flags,states[i].id,states[i].label,p->flags&states[i].flag ? "true" : "false",
                     XUI_TABLE_CELL_TYPE_BOOL)<0) return XUI_ERROR;
    return XUI_OK;
}

static int fillTree(xide_form_property_grid_view *view)
{
    xui_tree_view_node_t nodes[XUI_PROPERTY_GRID_VISIBLE_CAPACITY];
    char labels[XUI_PROPERTY_GRID_PROPERTY_CAPACITY][XUI_PROPERTY_GRID_NAME_CAPACITY+40];
    int count=0;
    for (int i=0;i<view->data->category_count;++i) {
        const uid_grid_category *category=&view->data->categories[i];
        nodes[count++]=(xui_tree_view_node_t){.iId=i+1,.iParent=-1,.sText=category->name,.bEnabled=1,.bExpanded=1};
        for (int j=0;j<view->data->property_count;++j) {
            const uid_grid_property *p=&view->data->properties[j];
            if (p->category!=i) continue;
            snprintf(labels[j],sizeof(labels[j]),"%s%.*s%s",j==view->initial ? "✓  " : "",
                XUI_PROPERTY_GRID_NAME_CAPACITY-1,p->name,p->flags&XUI_PROPERTY_FLAG_HIDDEN ? "  · 隐藏" : "");
            nodes[count++]=(xui_tree_view_node_t){.iId=PROPERTY_NODE+j,.iParent=i+1,.iDepth=1,.sText=labels[j],.bEnabled=1};
        }
    }
    int result=xuiTreeViewSetNodes(view->tree,count ? nodes : NULL,count);
    if (!result) result=xuiTreeViewSetSelected(view->tree,view->item>=0 ? PROPERTY_NODE+view->item :
        view->category>=0 ? view->category+1 : -1);
    return result;
}

static int refreshPreview(xide_form_property_grid_view *view)
{
    float scroll=xuiPropertyGridGetScroll(view->preview);
    uid_grid_layout layout=view->layout;
    /* The property form lets authors test the row editors. */
    layout.edit_mode=XUI_TABLE_GRID_EDIT_QUICK;
    layout.selection=view->initial;
    int result=uidGridApply(view->preview,view->data,&layout);
    if (!result && scroll>0) result=xuiPropertyGridSetScroll(view->preview,scroll);
    return result;
}

static int neighboringProperty(const xide_form_property_grid_view *view,int direction)
{
    for (int i=view->item+direction;i>=0 && i<view->data->property_count;i+=direction)
        if (view->data->properties[i].category==view->category) return i;
    return -1;
}

static void enableActions(xide_form_property_grid_view *view)
{
    int property=view->item>=0;
    int available[]={
        view->data->category_count<XUI_PROPERTY_GRID_CATEGORY_CAPACITY,
        view->category>=0 && view->data->property_count<XUI_PROPERTY_GRID_PROPERTY_CAPACITY,
        view->category>=0,
        property ? neighboringProperty(view,-1)>=0 : view->category>0,
        property ? neighboringProperty(view,1)>=0 : view->category>=0 && view->category+1<view->data->category_count,
        property, property && view->item!=view->initial,view->initial>=0
    };
    for (int i=ADD_GROUP;i<=CLEAR_SELECTION;++i) (void)xuiWidgetSetEnabled(view->actions[i],available[i]);
    (void)xuiWidgetSetEnabled(view->type,property);
}

static void update(xide_form_property_grid_view *view,int detail,int preview)
{
    view->syncing=1;
    int result=fillTree(view);
    if (!result && detail) result=fillDetails(view);
    if (!result && preview) result=refreshPreview(view);
    if (detail) {
        uid_grid_property *p=currentProperty(view);
        (void)xuiComboBoxSetSelected(view->type,p ? p->type : -1);
    }
    enableActions(view);
    view->syncing=0;
    status(view,result ? "无法刷新属性网格预览。" : "");
}

static void chooseEntry(xide_form_property_grid_view *view,int id)
{
    if (view->syncing || !view->data) return;
    int item=id>=PROPERTY_NODE ? id-PROPERTY_NODE : -1;
    int category=item>=0 && item<view->data->property_count ? view->data->properties[item].category : id-1;
    if (category<0 || category>=view->data->category_count || item>=view->data->property_count ||
        (item==view->item && category==view->category)) return;
    if (!endEdit(view->detail)) { update(view,0,0); return; }
    view->category=category;
    view->item=item;
    update(view,1,0);
}

static int applyAsset(const char *path,void *user)
{
    xide_form_property_grid_view *view=user;
    uid_grid_property *p=&view->data->properties[view->assetItem];
    char *value=view->assetDefault ? p->initial : p->value;
    if (!strcmp(value,path)) return UID_OK;
    strcpy(value,path);
    view->item=view->assetItem;
    view->category=p->category;
    update(view,1,1);
    return UID_OK;
}

static void openAsset(xide_form_property_grid_view *view,int item,int reset,xui_widget focus)
{
    uid_grid_property *p=&view->data->properties[item];
    view->assetItem=item;
    view->assetDefault=reset;
    int image=uidGridNativeType(p->type)==XUI_TABLE_CELL_TYPE_IMAGE;
    const xide_form_asset_desc desc={
        .title=reset ? (image ? "编辑重置图片" : "编辑重置文件") : (image ? "编辑初始图片" : "编辑初始文件"),
        .path=reset ? p->initial : p->value,.directory=view->directory,
        .filter=p->editor.filter,.action=p->editor.action,.focus=focus,.maxBytes=sizeof(p->value)-1,.image=image
    };
    if (xideFormAssetViewOpen(&view->asset,view->app,&desc,applyAsset,view))
        status(view,"无法打开属性资源编辑器。");
}

static int editAsset(xui_widget widget,int row,const char *key,xui_rect_t anchor,void *user)
{
    (void)anchor;
    xide_form_property_grid_view *view=user;
    int definition=widget==view->detail;
    int item=definition ? view->item : row;
    if (view->syncing || !view->data || item<0 || item>=view->data->property_count) return 0;
    uid_grid_property *p=&view->data->properties[item];
    int type=uidGridNativeType(p->type);
    if (!assetType(type)) return 0;
    if (!definition && (p->flags&(XUI_PROPERTY_FLAG_READONLY|XUI_PROPERTY_FLAG_DISABLED))) return 0;
    if (xideFormAssetViewIsOpen(view->asset) || !endEdit(definition ? view->preview : view->detail)) return 1;
    if (!definition) chooseEntry(view,PROPERTY_NODE+item);
    openAsset(view,item,definition && !strcmp(key,"default"),xuiPropertyGridGetTableView(widget));
    return 1;
}

static void treeSelected(xui_widget widget,int id,void *user)
{
    (void)widget;
    chooseEntry(user,id);
}

static void previewSelected(xui_widget widget,int row,const char *id,void *user)
{
    (void)widget;
    (void)id;
    if (row>=0) chooseEntry(user,PROPERTY_NODE+row);
}

static int textFits(xide_form_property_grid_view *view,const char *text,size_t capacity,const char *field)
{
    if (strlen(text)<capacity) {
        status(view,"");
        return 1;
    }
    char message[128];
    snprintf(message,sizeof(message),"%s最多支持 %zu 个 UTF-8 字节，请缩短后再确认。",field,capacity-1);
    status(view,message);
    return 0;
}

static int previewValid(xui_widget widget,int row,const char *id,const char *value,int type,void *user)
{
    (void)widget;
    (void)row;
    (void)id;
    (void)type;
    return textFits(user,value,XUI_PROPERTY_GRID_VALUE_CAPACITY,"初始值");
}

static void previewChanged(xui_widget widget,int row,const char *id,const char *value,int type,void *user)
{
    (void)widget;
    (void)id;
    (void)type;
    xide_form_property_grid_view *view=user;
    if (view->syncing || row<0 || row>=view->data->property_count || strlen(value)>=XUI_PROPERTY_GRID_VALUE_CAPACITY) return;
    strcpy(view->data->properties[row].value,value);
    update(view,1,0);
}

static int detailValid(xui_widget widget,int row,const char *key,const char *text,int type,void *user)
{
    (void)widget;
    (void)row;
    xide_form_property_grid_view *view=user;
    uid_grid_property *p=currentProperty(view);
    if (!strcmp(key,"name")) return *text && strlen(text)<XUI_PROPERTY_GRID_NAME_CAPACITY;
    if (!strcmp(key,"id")) {
        int exists=p ? uidGridPropertyIndex(view->data,text) : uidGridCategoryIndex(view->data,text);
        return *text && strlen(text)<XUI_PROPERTY_GRID_ID_CAPACITY &&
            (exists<0 || exists==(p ? view->item : view->category));
    }
    if (!strcmp(key,"description")) return textFits(view,text,XUI_PROPERTY_GRID_DESCRIPTION_CAPACITY,"说明");
    int isDefault=!strcmp(key,"default");
    if (!strcmp(key,"value") || isDefault) {
        if (!textFits(view,text,XUI_PROPERTY_GRID_VALUE_CAPACITY,isDefault ? "重置默认值" : "初始值")) return 0;
        if (p && p->type==UID_COLUMN_INTEGER && type==XUI_TABLE_CELL_TYPE_TEXT && *text)
            return validInteger(&p->editor.numbers,text);
    }
    return 1;
}

static void detailChanged(xui_widget widget,int row,const char *key,const char *text,int type,void *user)
{
    xide_form_property_grid_view *view=user;
    if (view->syncing || !currentCategory(view) || !detailValid(widget,row,key,text,type,user)) return;
    uid_grid_property *p=currentProperty(view);
    uid_grid_category *c=currentCategory(view);
    if (!strcmp(key,"name")) strcpy(p ? p->name : c->name,text);
    else if (!strcmp(key,"id")) strcpy(p ? p->id : c->id,text);
    else if (!p) c->expanded=!strcmp(text,"true");
    else if (!strcmp(key,"description")) strcpy(p->description,text);
    else if (!strcmp(key,"value")) strcpy(p->value,text);
    else if (!strcmp(key,"default")) strcpy(p->initial,text);
    else if (!strcmp(key,"category")) {
        char *end;
        long category=strtol(text,&end,10);
        if (!*end && end!=text && category>=0 && category<view->data->category_count)
            view->category=p->category=(int)category;
    } else {
        for (size_t i=0;i<sizeof(states)/sizeof(*states);++i) {
            if (strcmp(states[i].id,key)) continue;
            if (!strcmp(text,"true")) p->flags|=states[i].flag;
            else p->flags&=~states[i].flag;
            break;
        }
    }
    update(view,0,1);
}

static void typeSelected(xui_widget widget,int index,int value,void *user)
{
    (void)widget;
    (void)value;
    xide_form_property_grid_view *view=user;
    uid_grid_property *p=currentProperty(view);
    if (view->syncing || !p || index<0 || index>=UID_COLUMN_TYPES || index==p->type) return;
    if (!endEdit(view->detail) || !endEdit(view->preview)) return;
    p->type=index;
    update(view,1,1);
}

static void editorApplied(void *user)
{
    update(user,1,1);
}

static void addEntry(xide_form_property_grid_view *view,int group)
{
    uid_grid_data *data=view->data;
    if (group) {
        if (data->category_count>=XUI_PROPERTY_GRID_CATEGORY_CAPACITY) return;
        view->category=data->category_count;
        view->item=-1;
        uid_grid_category *c=&data->categories[view->category];
        *c=(uid_grid_category){.expanded=1};
        for (int n=1;;++n) {
            char id[XUI_PROPERTY_GRID_ID_CAPACITY];
            snprintf(id,sizeof(id),"group%d",n);
            if (uidGridCategoryIndex(data,id)>=0) continue;
            strcpy(c->id,id);
            snprintf(c->name,sizeof(c->name),"分类 %d",n);
            break;
        }
        ++data->category_count;
        return;
    }
    if (view->category<0 || data->property_count>=XUI_PROPERTY_GRID_PROPERTY_CAPACITY) return;
    view->item=data->property_count;
    uid_grid_property *p=&data->properties[view->item];
    *p=(uid_grid_property){.category=view->category,.editor={.type=-1,.selected=-1}};
    for (int n=1;;++n) {
        char id[XUI_PROPERTY_GRID_ID_CAPACITY];
        snprintf(id,sizeof(id),"property%d",n);
        if (uidGridPropertyIndex(data,id)>=0) continue;
        strcpy(p->id,id);
        snprintf(p->name,sizeof(p->name),"属性 %d",n);
        break;
    }
    ++data->property_count;
}

static void removeProperty(xide_form_property_grid_view *view,int index)
{
    uid_grid_data *data=view->data;
    uidTableEditorRuleClear(&data->properties[index].editor);
    --data->property_count;
    memmove(data->properties+index,data->properties+index+1,(size_t)(data->property_count-index)*sizeof(data->properties[0]));
    if (view->initial==index) view->initial=-1;
    else if (view->initial>index) --view->initial;
}

static void removeEntry(xide_form_property_grid_view *view)
{
    if (view->item>=0) { removeProperty(view,view->item); view->item=-1; return; }
    uid_grid_data *data=view->data;
    int category=view->category;
    if (category<0) return;
    for (int i=data->property_count-1;i>=0;--i) {
        if (data->properties[i].category==category) removeProperty(view,i);
        else if (data->properties[i].category>category) --data->properties[i].category;
    }
    --data->category_count;
    memmove(data->categories+category,data->categories+category+1,
            (size_t)(data->category_count-category)*sizeof(data->categories[0]));
    if (view->category>=data->category_count) --view->category;
}

static void reorder(xide_form_property_grid_view *view,int direction)
{
    uid_grid_data *data=view->data;
    if (view->item>=0) {
        int from=view->item,to=neighboringProperty(view,direction);
        if (to<0) return;
        uid_grid_property moved=data->properties[from];
        data->properties[from]=data->properties[to];
        data->properties[to]=moved;
        if (view->initial==from) view->initial=to;
        else if (view->initial==to) view->initial=from;
        view->item=to;
        return;
    }
    int from=view->category,to=from+direction;
    if (from<0 || to<0 || to>=data->category_count) return;
    uid_grid_category moved=data->categories[from];
    data->categories[from]=data->categories[to];
    data->categories[to]=moved;
    for (int i=0;i<data->property_count;++i) {
        int *category=&data->properties[i].category;
        if (*category==from) *category=to;
        else if (*category==to) *category=from;
    }
    view->category=to;
}

static void apply(xide_form_property_grid_view *view)
{
    if (!uidAcceptResult(view->doc,view->documentId,view->revision)) {
        status(view,"窗体已更新，请重新打开属性网格表单。");
        return;
    }
    char *json=NULL;
    int result=uidGridDataWrite(view->data,&json);
    if (!result && (view->initial!=view->initialSelection || strcmp(json,view->initialProperties))) {
        const uid_change changes[]={
            {view->node,"data.properties",uidArray(json)},{view->node,"data.selected",uidNumber(view->initial)}
        };
        result=uidSetProperties(view->doc,changes,2);
    }
    uidFree(json);
    if (!result) (void)xideDialogSetOpen(view->window,0);
    else status(view,"无法保存属性网格。");
}

static void action(xui_widget widget,void *user)
{
    xide_form_property_grid_view *view=user;
    int id=0;
    while (id<ACTION_COUNT && widget!=view->actions[id]) ++id;
    if (id==ACTION_COUNT) return;
    if (id==CANCEL) {
        xideFormAssetViewClose(view->asset);
        (void)xuiPropertyGridEndEdit(view->detail,0);
        (void)xuiPropertyGridEndEdit(view->preview,0);
        (void)xideDialogSetOpen(view->window,0);
        return;
    }
    if (!endEdit(view->detail) || !endEdit(view->preview)) return;
    if (id==APPLY) { apply(view); return; }
    if (id==CONFIGURE) {
        uid_grid_property *p=currentProperty(view);
        if (p && xideFormPropertyValueEditorOpen(&view->valueEditor,view->app,p,widget,editorApplied,view))
            status(view,"无法打开值编辑器配置。");
        return;
    }
    if (id==ADD_GROUP || id==ADD_ITEM) addEntry(view,id==ADD_GROUP);
    else if (id==REMOVE) removeEntry(view);
    else if (id==UP || id==DOWN) reorder(view,id==UP ? -1 : 1);
    else if (id==SELECT) view->initial=view->item;
    else if (id==CLEAR_SELECTION) view->initial=-1;
    update(view,1,1);
}

#define TRY(call) do { int result=(call); if (result) return result; } while (0)
static int build(xide_form_property_grid_view *view)
{
    xide_app *app=view->app;
    xui_context context=app->context;
    xui_font font=app->uiFont;
    TRY(xideDialogCreate(app,&view->window,"编辑属性网格",1000,678,16));
    TRY(xideDialogFormBegin(view->window,910,620));
    TRY(uidGridCreate(context,font,&view->preview));
    TRY(xuiWidgetSetAccessibleName(view->preview,"原生属性网格预览"));
    TRY(xuiPropertyGridSetSelect(view->preview,previewSelected,view));
    TRY(xuiPropertyGridSetValidate(view->preview,previewValid,view));
    TRY(xuiPropertyGridSetChange(view->preview,previewChanged,view));
    TRY(xuiPropertyGridSetGlobalAction(view->preview,editAsset,view));
    TRY(xideDialogFormBlock(view->window,view->preview,200,1));
    TRY(xuiTreeViewCreate(context,&view->tree,NULL));
    if (font) TRY(xuiTreeViewSetFont(view->tree,font));
    TRY(xuiWidgetSetAccessibleName(view->tree,"分类和属性树"));
    TRY(xuiTreeViewSetSelect(view->tree,treeSelected,view));
    TRY(xuiWidgetCreate(context,&view->side));
    TRY(xuiWidgetSetLayoutType(view->side,XUI_LAYOUT_COLUMN));
    TRY(xuiWidgetCreate(context,&view->propertyHeader));
    TRY(xuiWidgetSetLayoutType(view->propertyHeader,XUI_LAYOUT_ROW));
    TRY(xuiWidgetSetSizeMode(view->propertyHeader,XUI_SIZE_FILL,XUI_SIZE_FIXED));
    TRY(xuiWidgetSetPreferredSize(view->propertyHeader,(xui_vec2_t){0,xideUiHeight(app,29)}));
    const char *types[UID_COLUMN_TYPES];
    for (int i=0;i<UID_COLUMN_TYPES;++i) types[i]=uidGridTypeName(i);
    xui_combobox_desc_t type={.iSize=sizeof(type),.pFont=font,.arrItems=types,.iItemCount=UID_COLUMN_TYPES,.iSelected=-1};
    TRY(xuiComboBoxCreate(context,&view->type,&type));
    TRY(xuiComboBoxSetPopupMaxHeight(view->type,xideUiHeight(app,430)));
    TRY(xuiWidgetSetAccessibleName(view->type,"属性值类型"));
    TRY(xuiComboBoxSetSelect(view->type,typeSelected,view));
    TRY(xuiWidgetSetSizeMode(view->type,XUI_SIZE_FILL,XUI_SIZE_FILL));
    TRY(xuiWidgetAddChild(view->propertyHeader,view->type));
    TRY(xuiWidgetAddChild(view->side,view->propertyHeader));
    TRY(uidGridCreate(context,font,&view->detail));
    TRY(xuiWidgetSetAccessibleName(view->detail,"属性定义"));
    TRY(xuiPropertyGridSetMetrics(view->detail,140,26,24));
    TRY(xuiPropertyGridSetDescriptionMode(view->detail,XUI_PROPERTY_GRID_DESCRIPTION_NONE,0));
    TRY(xuiPropertyGridSetEditMode(view->detail,XUI_TABLE_GRID_EDIT_QUICK));
    TRY(xuiPropertyGridSetValidate(view->detail,detailValid,view));
    TRY(xuiPropertyGridSetChange(view->detail,detailChanged,view));
    TRY(xuiWidgetSetSizeMode(view->detail,XUI_SIZE_FILL,XUI_SIZE_FILL));
    TRY(xuiWidgetAddChild(view->side,view->detail));
    xui_widget columns[]={view->tree,view->side};
    TRY(xideDialogFormRow(view->window,columns,2,262,1));
    const char *const titles[]={"添加分类","添加属性","删除所选及其内容","上移","下移","编辑器配置",
        "设为初始选中","清除初始选中","取消","应用"};
    for (int i=0;i<ACTION_COUNT;++i) {
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=font,.sText=titles[i]};
        TRY(xuiButtonCreate(context,&view->actions[i],&button));
        TRY(xuiButtonSetClick(view->actions[i],action,view));
    }
    TRY(xideDialogFormRow(view->window,view->actions,5,30,0));
    TRY(xideDialogFormRow(view->window,view->actions+CONFIGURE,3,30,0));
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=font,.sText=""};
    TRY(xuiLabelCreate(context,&view->status,&label));
    TRY(xuiWidgetSetAccessibleName(view->status,"属性网格编辑状态"));
    TRY(xideDialogFormBlock(view->window,view->status,22,0));
    TRY(xideDialogFormActions(view->window,view->actions+CANCEL,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

int xideFormPropertyGridViewOpen(xide_form_property_grid_view **owner,xide_app *app,
                                 uid_document *doc,uid_id node,const char *formPath,xui_widget focus,int item)
{
    xide_form_property_grid_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        if (build(view)!=XUI_OK) { xideFormPropertyGridViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormPropertyGridViewIsOpen(view)) return UID_BUSY;
    uid_grid_data *data;
    int result=uidGridDataGet(doc,node,&data);
    if (result) return result;
    char *directory=xidePathDirectory(formPath);
    if (!directory) { uidGridDataDestroy(data); return UID_ERROR; }
    free(view->directory);
    view->directory=directory;
    uidGridDataDestroy(view->data);
    view->data=data;
    view->doc=doc;
    view->node=node;
    view->documentId=uidDocumentId(doc);
    view->revision=uidDocumentRevision(doc);
    view->layout=uidGridLayout(doc,node,1);
    view->initial=view->layout.selection<data->property_count ? view->layout.selection : -1;
    int targeted=item>=0 && item<data->property_count;
    view->item=targeted ? item : view->initial>=0 ? view->initial : data->property_count ? 0 : -1;
    view->category=view->item>=0 ? data->properties[view->item].category : data->category_count ? 0 : -1;
    update(view,1,1);
    uidFree(view->initialProperties);
    view->initialProperties=NULL;
    result=uidGridDataWrite(view->data,&view->initialProperties);
    if (result) return result;
    view->initialSelection=view->initial;
    (void)xideDialogSetFocusRestore(view->window,focus);
    result=xideDialogSetOpen(view->window,1);
    if (!result && targeted && assetType(uidGridNativeType(currentProperty(view)->type)))
        openAsset(view,item,0,xuiPropertyGridGetTableView(view->detail));
    return result;
}

int xideFormPropertyGridViewIsOpen(const xide_form_property_grid_view *view)
{
    return view && (xideDialogIsOpen(view->window) || xideFormTableEditorsViewIsOpen(view->valueEditor) ||
        xideFormAssetViewIsOpen(view->asset));
}

void xideFormPropertyGridViewDestroy(xide_form_property_grid_view *view)
{
    if (!view) return;
    xideFormAssetViewDestroy(view->asset);
    xideFormTableEditorsViewDestroy(view->valueEditor);
    const xui_widget controls[]={view->type,view->detail,view->propertyHeader,view->side,view->tree,view->preview,view->status};
    for (size_t i=0;i<sizeof(controls)/sizeof(*controls);++i)
        if (controls[i] && !xuiWidgetGetParent(controls[i])) (void)xuiWidgetDestroy(controls[i]);
    for (int i=0;i<ACTION_COUNT;++i)
        if (view->actions[i] && !xuiWidgetGetParent(view->actions[i])) (void)xuiWidgetDestroy(view->actions[i]);
    if (view->window) xideDialogDestroy(view->window);
    uidGridDataDestroy(view->data);
    uidFree(view->initialProperties);
    free(view->directory);
    free(view);
}
