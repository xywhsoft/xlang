#include "ui/form_graph_view.h"
#include "ui/dialog.h"
#include "designer/uid/uid_workflow.h"
#include "xrt.h"
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct xide_form_graph_view {
    xide_app *app;
    uid_document *doc;
    uid_id node;
    uint64_t identity,revision;
    int part,index,item_index,syncing,workflow;
    unsigned changed,selection_changed;
    xvalue *rows[UID_GRAPH_PART_COUNT];
    char *selected_node,*selected_edge;
    char row_caption[320];
    xui_widget window,preview,canvas,list,detail,kind,collection,note,add,remove,apply,cancel;
    xui_widget add_item,remove_item,move_item_up,move_item_down;
};

enum { CONFIG_TEXT, CONFIG_INTEGER, CONFIG_NUMBER, CONFIG_BOOLEAN, CONFIG_LIST, CONFIG_NULL, CONFIG_OBJECT };
static const char *config_kinds[]={"文本","整数","小数","开关","列表","空值","对象"};

#define TRY(CALL) do { int result_=(CALL); if (result_!=XUI_OK) return result_; } while (0)
static xvalue *text_value(const char *text)
{
    return xrtValueString((xstrview){text,strlen(text)});
}

static int configure_type(const xvalue *value)
{
    if (!value) return CONFIG_TEXT;
    switch (xrtValueType(value)) {
    case XVALUE_INT: return CONFIG_INTEGER;
    case XVALUE_FLOAT: return CONFIG_NUMBER;
    case XVALUE_BOOL: return CONFIG_BOOLEAN;
    case XVALUE_ARRAY: return CONFIG_LIST;
    case XVALUE_OBJECT: return CONFIG_OBJECT;
    case XVALUE_NULL: return CONFIG_NULL;
    default: return CONFIG_TEXT;
    }
}

static xvalue *selected_row(xide_form_graph_view *view)
{
    return view->index>=0 ? xrtValueArrayAt(view->rows[view->part],(size_t)view->index) : NULL;
}

static const char *owner_key(int part)
{
    if (part==UID_GRAPH_CONFIGS || part==UID_GRAPH_PORTS) return "node";
    if (part==UID_GRAPH_TYPE_PORTS || part==UID_GRAPH_CONFIG_FIELDS) return "type";
    return NULL;
}

static int has_value_kind(int part)
{
    return part==UID_GRAPH_CONFIGS || part==UID_GRAPH_CONFIG_FIELDS || part==UID_GRAPH_VARIABLES;
}

static const char *list_key_at(const xide_form_graph_view *view,int index)
{
    if (!view->collection) return "value";
    if (view->part==UID_GRAPH_TYPES) return index==1 ? "outputs" : "inputs";
    return index==2 ? "value" : index==1 ? "children" : "options";
}

static const char *list_key(const xide_form_graph_view *view)
{
    return list_key_at(view,view->collection ? xuiComboBoxGetSelected(view->collection) : 0);
}

static const char *item_prefix(const char *key)
{
    return !strcmp(key,"value") ? "item" : key;
}

static int property_item(const char *property,const char *key)
{
    if (!property) return -1;
    const char *prefix=item_prefix(key);
    size_t length=strlen(prefix);
    if (strncmp(property,prefix,length) || property[length]!='.') return -1;
    const char *text=property+length+1;
    char *end;
    long index=strtol(text,&end,10);
    return end!=text && !*end && index>=0 && index<INT_MAX ? (int)index : -1;
}

static xvalue *row_by_id(xvalue *rows,const char *id)
{
    for (size_t i=0;rows && i<xrtValueCount(rows);++i) {
        xvalue *row=xrtValueArrayAt(rows,i);
        if (!strcmp(uidGraphText(row,"id",""),id)) return row;
    }
    return NULL;
}

static void status(xide_form_graph_view *view,const char *message)
{
    if (view->note) (void)xuiLabelSetText(view->note,message);
    xgeRenderRequest();
}

static int finish_edit(xide_form_graph_view *view)
{
    return !xuiPropertyGridIsEditing(view->detail) || xuiPropertyGridEndEdit(view->detail,1)>0;
}

static int add_field(xui_widget grid,int group,const char *key,const char *label,const char *value,int type,int flags)
{
    const xui_property_desc_t desc={.sId=key,.sName=label,.sValue=value,.sDefaultValue=value,.iType=type,.iFlags=flags};
    return xuiPropertyGridAddProperty(grid,group,&desc);
}

static int enum_field(const xide_form_graph_view *view,int group,const uid_graph_field *field,int value)
{
    xui_combobox_item_t items[UID_MAX_CHOICES+1];
    int count=0;
    char inherited[96]="使用默认走线";
    if (atoi(field->initial)<0) {
        uid_value route;
        if (uidGetProperty(view->doc,view->node,"behavior.defaultRoute",&route)==UID_OK &&
            route.kind==UID_NUMBER && route.number>=0 && route.number<field->choice_count)
            snprintf(inherited,sizeof(inherited),"使用默认走线（%s）",field->choices[(int)route.number]);
        items[count++]=(xui_combobox_item_t){.sText=inherited,.iValue=-1,.bEnabled=1};
    }
    for (int i=0;i<field->choice_count;++i)
        items[count++]=(xui_combobox_item_t){.sText=field->choices[i],.iValue=i,.bEnabled=1};
    char number[16];
    snprintf(number,sizeof(number),"%d",value);
    int property=add_field(view->detail,group,field->id,field->label,number,XUI_TABLE_CELL_TYPE_ENUM,0);
    if (property<0) return UID_ERROR;
    const xui_table_grid_editor_config_t config={.iPrecision=-1,.bEnumUseValue=1,
        .iEnumSelectedValue=value,.arrEnumItemData=items,.iEnumItemCount=count};
    return xuiPropertyGridSetEditorConfig(view->detail,property,&config);
}

static int edit_scalar(xui_widget grid,int group,const char *id,const char *label,const xvalue *value)
{
    char text[66];
    xstrview string;
    int64 whole;
    double number;
    bool enabled;
    int type=XUI_TABLE_CELL_TYPE_TEXT,flags=0;
    const char *display="";
    if (value && xrtValueType(value)==XVALUE_STRING && xrtValueGetString(value,&string)) display=string.Data;
    else if (value && xrtValueType(value)==XVALUE_INT && xrtValueGetInt(value,&whole)) {
        snprintf(text,sizeof(text),"%" PRId64,(int64_t)whole);
        display=text;
    } else if (value && xrtValueType(value)==XVALUE_FLOAT && xrtValueGetFloat(value,&number)) {
        snprintf(text,sizeof(text),"%.16g",number);
        display=text;
        type=XUI_TABLE_CELL_TYPE_FLOAT;
    } else if (value && xrtValueType(value)==XVALUE_BOOL && xrtValueGetBool(value,&enabled)) {
        display=enabled ? "true" : "false";
        type=XUI_TABLE_CELL_TYPE_BOOL;
    } else if (value) {
        display=config_kinds[configure_type(value)];
        flags=XUI_PROPERTY_FLAG_READONLY;
    }
    return add_field(grid,group,id,label,display,type,flags)>=0 ? UID_OK : UID_ERROR;
}

static int reference_options(xide_form_graph_view *view,const xvalue *row,const char *key,const char **items,int *selected)
{
    const char *owner=NULL;
    const char *owner_field="node";
    int direction=-1;
    xvalue *rows=NULL;
    if (!strcmp(key,"node") || !strcmp(key,"fromNode") || !strcmp(key,"toNode")) rows=view->rows[UID_GRAPH_NODES];
    else if (!strcmp(key,"edge")) rows=view->rows[UID_GRAPH_EDGES];
    else if (view->workflow && !strcmp(key,"type") && view->part!=UID_GRAPH_VARIABLES) rows=view->rows[UID_GRAPH_TYPES];
    else if (!strcmp(key,"fromPort") || !strcmp(key,"toPort")) {
        direction=!strcmp(key,"fromPort") ? XUI_FLOW_PORT_OUTPUT : XUI_FLOW_PORT_INPUT;
        owner=uidGraphText(row,direction==XUI_FLOW_PORT_OUTPUT ? "fromNode" : "toNode","");
        if (view->workflow) {
            const xvalue *node=row_by_id(view->rows[UID_GRAPH_NODES],owner);
            owner=uidGraphText(node,"type","");
            owner_field="type";
            rows=view->rows[UID_GRAPH_TYPE_PORTS];
        } else rows=view->rows[UID_GRAPH_PORTS];
    }
    if (!rows) return 0;
    int count=1;
    items[0]="";
    const char *current=uidGraphText(row,key,"");
    *selected=*current ? -1 : 0;
    for (size_t i=0;i<xrtValueCount(rows);++i) {
        const xvalue *option=xrtValueArrayAt(rows,i);
        if (owner && (!*owner || strcmp(owner,uidGraphText(option,owner_field,"")) ||
                (int)uidGraphNumber(option,"direction",0)!=direction)) continue;
        const char *id=uidGraphText(option,"id","");
        if (!*id) continue;
        if (count==XUI_PROPERTY_GRID_OPTION_CAPACITY) return 0;
        items[count]=id;
        if (!strcmp(current,id)) *selected=count;
        ++count;
    }
    if (view->workflow && owner && *owner) {
        const xvalue *type=row_by_id(view->rows[UID_GRAPH_TYPES],owner);
        const xvalue *shortcuts=uidGraphField(type,direction==XUI_FLOW_PORT_OUTPUT ? "outputs" : "inputs");
        for (size_t i=0;shortcuts && i<xrtValueCount(shortcuts);++i) {
            const xvalue *value=xrtValueArrayAt(shortcuts,i);
            xstrview id;
            if (xrtValueType(value)!=XVALUE_STRING || !xrtValueGetString(value,&id) || !id.Size) continue;
            int j=1;
            while (j<count && strcmp(items[j],id.Data)) ++j;
            if (j<count) continue;
            if (count==XUI_PROPERTY_GRID_OPTION_CAPACITY) return 0;
            items[count]=id.Data;
            if (!strcmp(current,id.Data)) *selected=count;
            ++count;
        }
    }
    if (*selected<0) {
        if (count==XUI_PROPERTY_GRID_OPTION_CAPACITY) return 0;
        *selected=count;
        items[count++]=current;
    }
    return count;
}

static int set_reference_options(xui_widget grid,int index,const char **items,int count,int selected)
{
    const xui_table_grid_editor_config_t config={.arrEnumItems=items,.iEnumItemCount=count,
        .iEnumSelected=selected,.iPrecision=-1};
    return xuiPropertyGridSetEditorConfig(grid,index,&config);
}

static const xvalue *config_schema_field(xide_form_graph_view *view,const xvalue *row)
{
    if (!view->workflow || view->part!=UID_GRAPH_CONFIGS) return NULL;
    const xvalue *node=row_by_id(view->rows[UID_GRAPH_NODES],uidGraphText(row,"node",""));
    if (!node) return NULL;
    const char *type=uidGraphText(node,"type",""),*key=uidGraphText(row,"key","");
    const xvalue *fields=view->rows[UID_GRAPH_CONFIG_FIELDS];
    for (size_t i=0;fields && i<xrtValueCount(fields);++i) {
        const xvalue *field=xrtValueArrayAt(fields,i);
        if (!strcmp(uidGraphText(field,"type",""),type) && !strcmp(uidGraphText(field,"id",""),key)) return field;
    }
    return NULL;
}

static int config_value_field(xide_form_graph_view *view,const xvalue *row,int group,const char *id,
                              const char *label,const xvalue *value,int list_item)
{
    const xvalue *schema=config_schema_field(view,row);
    const int expected=list_item ? XUI_WORKFLOW_CONFIG_FIELD_MULTI_SELECT : XUI_WORKFLOW_CONFIG_FIELD_SELECT;
    const xvalue *options=uidGraphField(schema,"options");
    if (!options || xrtValueType(options)!=XVALUE_ARRAY || (int)uidGraphNumber(schema,"kind",0)!=expected ||
        configure_type(value)!=CONFIG_TEXT)
        return edit_scalar(view->detail,group,id,label,value);
    const char *items[XUI_PROPERTY_GRID_OPTION_CAPACITY];
    int count=0,selected=-1;
    xstrview current={"",0};
    if (value) (void)xrtValueGetString(value,&current);
    for (size_t i=0;i<xrtValueCount(options);++i) {
        const xvalue *option=xrtValueArrayAt(options,i);
        xstrview name;
        if (xrtValueType(option)!=XVALUE_STRING || !xrtValueGetString(option,&name)) continue;
        if (count==XUI_PROPERTY_GRID_OPTION_CAPACITY) return edit_scalar(view->detail,group,id,label,value);
        items[count]=name.Data;
        if (!strcmp(name.Data,current.Data)) selected=count;
        ++count;
    }
    if (!count || (selected<0 && count==XUI_PROPERTY_GRID_OPTION_CAPACITY))
        return edit_scalar(view->detail,group,id,label,value);
    if (selected<0) {
        selected=count;
        items[count++]=current.Data;
    }
    const int property=add_field(view->detail,group,id,label,current.Data,XUI_TABLE_CELL_TYPE_ENUM,0);
    return property<0 ? UID_ERROR : set_reference_options(view->detail,property,items,count,selected);
}

static int list_buttons(xide_form_graph_view *view,const xvalue *row)
{
    if (!view->add_item) return XUI_OK;
    const char *key=list_key(view);
    const xvalue *list=uidGraphField(row,key);
    int existing=list && xrtValueType(list)==XVALUE_ARRAY;
    int enabled=row && (strcmp(key,"value") || existing);
    int count=existing ? (int)xrtValueCount(list) : 0;
    int selected=view->item_index>=0 && view->item_index<count;
    TRY(xuiWidgetSetEnabled(view->add_item,enabled));
    TRY(xuiWidgetSetEnabled(view->remove_item,selected));
    TRY(xuiWidgetSetEnabled(view->move_item_up,selected && view->item_index>0));
    return xuiWidgetSetEnabled(view->move_item_down,selected && view->item_index<count-1);
}

static int fields(xide_form_graph_view *view)
{
    xui_widget grid=view->detail;
    TRY(xuiPropertyGridClear(grid));
    xvalue *row=selected_row(view);
    TRY(xuiWidgetSetEnabled(view->remove,row!=NULL));
    if (view->kind) {
        const xvalue *value=uidGraphField(row,"value");
        int kind=!value && view->part!=UID_GRAPH_CONFIGS ? CONFIG_NULL : configure_type(value);
        TRY(xuiWidgetSetEnabled(view->kind,row!=NULL));
        TRY(xuiComboBoxSetSelected(view->kind,kind));
    }
    if (view->collection) TRY(xuiWidgetSetEnabled(view->collection,row!=NULL));
    TRY(list_buttons(view,row));
    if (!row) return XUI_OK;
    const uid_graph_part *schema=uidGraphPart(view->part);
    int group=xuiPropertyGridAddCategory(grid,"record",schema->label,1);
    if (group<0) return UID_ERROR;
    for (int i=0;i<schema->count;++i) {
        const uid_graph_field *field=&schema->fields[i];
        if (field->kind==UID_GRAPH_ENUM) {
            TRY(enum_field(view,group,field,(int)uidGraphNumber(row,field->id,atoi(field->initial))));
            continue;
        }
        if (field->kind==UID_GRAPH_VALUE || field->kind==UID_GRAPH_LIST) {
            const xvalue *value=uidGraphField(row,field->id);
            int kind=configure_type(value);
            if (kind==CONFIG_LIST) {
                for (size_t item=0;item<xrtValueCount(value);++item) {
                    char key[48],label[66];
                    const char *prefix=field->kind==UID_GRAPH_LIST ? field->id : "item";
                    snprintf(key,sizeof(key),"%s.%zu",prefix,item);
                    snprintf(label,sizeof(label),"%s %zu",field->kind==UID_GRAPH_LIST ? field->label : "列表项",item+1);
                    TRY(config_value_field(view,row,group,key,label,xrtValueArrayAt(value,item),field->kind==UID_GRAPH_VALUE));
                }
            } else if (kind==CONFIG_OBJECT) {
                for (size_t item=0;item<xrtValueCount(value);++item) {
                    char key[32];
                    xstrview name;
                    const xvalue *member=xrtValueObjectAt(value,item,&name);
                    snprintf(key,sizeof(key),"member.%zu",item);
                    TRY(edit_scalar(grid,group,key,name.Data,member));
                }
            } else if (field->kind==UID_GRAPH_VALUE) TRY(config_value_field(view,row,group,field->id,field->label,value,0));
            continue;
        }
        char number[40];
        const char *items[XUI_PROPERTY_GRID_OPTION_CAPACITY];
        int selected=-1,count=0;
        const char *value=uidGraphText(row,field->id,field->initial);
        int type=XUI_TABLE_CELL_TYPE_TEXT;
        if (field->kind==UID_GRAPH_NUMBER || field->kind==UID_GRAPH_OPTIONAL_NUMBER) {
            const double numeric=uidGraphNumber(row,field->id,NAN);
            if (field->kind==UID_GRAPH_OPTIONAL_NUMBER && isnan(numeric)) number[0]='\0';
            else snprintf(number,sizeof(number),"%.9g",isnan(numeric) ? atof(field->initial) : numeric);
            value=number;
            type=XUI_TABLE_CELL_TYPE_FLOAT;
        } else if (field->kind==UID_GRAPH_BOOLEAN) {
            value=uidGraphBool(row,field->id) ? "true" : "false";
            type=XUI_TABLE_CELL_TYPE_BOOL;
        } else if ((count=reference_options(view,row,field->id,items,&selected))>0) {
            type=XUI_TABLE_CELL_TYPE_ENUM;
        }
        int property=add_field(grid,group,field->id,field->label,value,type,0);
        if (property<0) return UID_ERROR;
        if (count>0) TRY(set_reference_options(grid,property,items,count,selected));
        if (field->kind==UID_GRAPH_OPTIONAL_NUMBER) {
            const xui_table_grid_editor_config_t config={.iPrecision=-1,.bNullable=1};
            TRY(xuiPropertyGridSetEditorConfig(grid,property,&config));
        }
    }
    if (view->item_index>=0 && view->add_item) {
        char key[48];
        snprintf(key,sizeof(key),"%s.%d",item_prefix(list_key(view)),view->item_index);
        int property=xuiPropertyGridFindProperty(grid,key);
        if (property>=0) {
            TRY(xuiPropertyGridSetSelected(grid,property));
            for (int i=0;i<xuiPropertyGridGetVisibleCount(grid);++i) {
                if (xuiPropertyGridGetVisibleProperty(grid,i)!=property) continue;
                TRY(xuiTableViewEnsureCellVisible(xuiPropertyGridGetTableView(grid),i,0));
                break;
            }
        } else view->item_index=-1;
    }
    return list_buttons(view,row);
}

static const char *list_text(xui_widget widget,int index,void *user)
{
    (void)widget;
    xide_form_graph_view *view=user;
    const uid_graph_part *schema=uidGraphPart(view->part);
    const xvalue *row=xrtValueArrayAt(view->rows[view->part],(size_t)index);
    const char *id=uidGraphText(row,schema->fields[schema->identity].id,"");
    const char *key=owner_key(view->part);
    if (key && view->workflow) {
        snprintf(view->row_caption,sizeof(view->row_caption),"%s  ·  %s",uidGraphText(row,key,""),id);
        return view->row_caption;
    }
    return *id ? id : "未命名";
}

static int highlight(xide_form_graph_view *view)
{
    xui_flow_graph graph=xuiFlowGraphWidgetGetGraph(view->canvas);
    if (!graph) return UID_INVALID;
    const xvalue *row=selected_row(view);
    const char *node=uidGraphText(row,view->part==UID_GRAPH_NODES ? "id" : "node","");
    const char *edge=uidGraphText(row,view->part==UID_GRAPH_EDGES ? "id" : "edge","");
    if (row) {
        TRY(xuiFlowGraphClearSelection(graph));
        if (*node && xuiFlowGraphFindNode(graph,node)>=0) TRY(xuiFlowGraphSelectNode(graph,node,1));
        if (*edge && xuiFlowGraphFindEdge(graph,edge)>=0) TRY(xuiFlowGraphSelectEdge(graph,edge,1));
    }
    if (view->workflow && row && (view->part==UID_GRAPH_TYPES || view->part==UID_GRAPH_TYPE_PORTS ||
                                  view->part==UID_GRAPH_CONFIG_FIELDS)) {
        const char *type=uidGraphText(row,view->part==UID_GRAPH_TYPES ? "id" : "type","");
        for (int i=0;i<xuiFlowGraphGetNodeCount(graph);++i) {
            xui_flow_node_info_t info={.iSize=sizeof(info)};
            TRY(xuiFlowGraphGetNode(graph,i,&info));
            if (!strcmp(info.sType,type)) TRY(xuiFlowGraphSelectNode(graph,info.sId,1));
        }
    }
    return xuiWidgetInvalidate(view->canvas,XUI_WIDGET_DIRTY_CACHE|XUI_WIDGET_DIRTY_RENDER);
}

static int preview(xide_form_graph_view *view)
{
    TRY(uidGraphUpdateWidget(view->doc,view->node,view->rows,view->preview,1));
    return highlight(view);
}

static void refresh(xide_form_graph_view *view)
{
    view->syncing=1;
    int count=(int)xrtValueCount(view->rows[view->part]);
    if (view->index>=count) view->index=count-1;
    int result=xuiListViewSetVirtualItems(view->list,count,list_text,view);
    if (!result) result=xuiListViewSetSelected(view->list,view->index);
    if (!result) result=fields(view);
    if (!result) result=preview(view);
    view->syncing=0;
    status(view,result ? "检查 ID、位置与连线端点后重试。" : "");
}

static int referenced(const xvalue *row,const char *field,const char *id)
{
    return !strcmp(uidGraphText(row,field,""),id);
}

static int selected_id(xide_form_graph_view *view,int edge,const char *previous,const char *next)
{
    char **stored=edge ? &view->selected_edge : &view->selected_node;
    if (strcmp(*stored,previous)) return UID_OK;
    char *copy=strdup(next);
    if (!copy) return UID_ERROR;
    free(*stored);
    *stored=copy;
    view->selection_changed|=1u<<edge;
    return UID_OK;
}

static int rewrite_references(xide_form_graph_view *view,int part,const char *field,const char *previous,const char *next,
                              const char *scope_field,const char *scope)
{
    xvalue *rows=view->rows[part];
    if (!rows) return UID_OK;
    for (size_t i=xrtValueCount(rows);i>0;--i) {
        xvalue *row=xrtValueArrayAt(rows,i-1);
        if (!referenced(row,field,previous) || (scope_field && !referenced(row,scope_field,scope))) continue;
        if (next) {
            TRY(uidGraphSetField(row,field,text_value(next)));
        } else {
            if (part==UID_GRAPH_EDGES) {
                const char *id=uidGraphText(row,"id","");
                TRY(rewrite_references(view,UID_GRAPH_DIAGNOSTICS,"edge",id,"",NULL,NULL));
                TRY(selected_id(view,1,id,""));
            }
            if (!xrtValueArrayRemove(rows,i-1,1)) return UID_ERROR;
        }
        view->changed|=1u<<part;
    }
    return UID_OK;
}

static int rewrite_node_references(xide_form_graph_view *view,const char *previous,const char *next)
{
    TRY(rewrite_references(view,UID_GRAPH_PORTS,"node",previous,next,NULL,NULL));
    TRY(rewrite_references(view,UID_GRAPH_CONFIGS,"node",previous,next,NULL,NULL));
    TRY(rewrite_references(view,UID_GRAPH_EDGES,"fromNode",previous,next,NULL,NULL));
    TRY(rewrite_references(view,UID_GRAPH_EDGES,"toNode",previous,next,NULL,NULL));
    TRY(rewrite_references(view,UID_GRAPH_DIAGNOSTICS,"node",previous,next ? next : "",NULL,NULL));
    return selected_id(view,0,previous,next ? next : "");
}

static int rewrite_list(xvalue *list,const char *previous,const char *next,int *changed)
{
    if (!list || xrtValueType(list)!=XVALUE_ARRAY) return UID_OK;
    for (size_t i=xrtValueCount(list);i>0;--i) {
        const xvalue *item=xrtValueArrayAt(list,i-1);
        xstrview id;
        if (xrtValueType(item)!=XVALUE_STRING || !xrtValueGetString(item,&id) || strcmp(id.Data,previous)) continue;
        const int okay=next ? xrtValueArraySetNew(list,i-1,text_value(next)) : xrtValueArrayRemove(list,i-1,1);
        if (!okay) return UID_ERROR;
        *changed=1;
    }
    return UID_OK;
}

static int rewrite_type_edges(xide_form_graph_view *view,const char *type,int direction,const char *previous,const char *next)
{
    const xvalue *nodes=view->rows[UID_GRAPH_NODES];
    const char *endpoint=direction==XUI_FLOW_PORT_OUTPUT ? "fromPort" : "toPort";
    const char *node_key=direction==XUI_FLOW_PORT_OUTPUT ? "fromNode" : "toNode";
    for (size_t i=0;i<xrtValueCount(nodes);++i) {
        const xvalue *node=xrtValueArrayAt(nodes,i);
        if (referenced(node,"type",type))
            TRY(rewrite_references(view,UID_GRAPH_EDGES,endpoint,previous,next,node_key,uidGraphText(node,"id","")));
    }
    return UID_OK;
}

static int rewrite_type_port(xide_form_graph_view *view,const char *type,int direction,const char *previous,const char *next)
{
    xvalue *definition=row_by_id(view->rows[UID_GRAPH_TYPES],type);
    xvalue *list=(xvalue*)uidGraphField(definition,direction==XUI_FLOW_PORT_OUTPUT ? "outputs" : "inputs");
    int changed=0;
    TRY(rewrite_list(list,previous,next,&changed));
    if (changed) view->changed|=1u<<UID_GRAPH_TYPES;
    return rewrite_type_edges(view,type,direction,previous,next);
}

static int shortcut_direction(const char *key)
{
    return !strcmp(key,"outputs") ? XUI_FLOW_PORT_OUTPUT : XUI_FLOW_PORT_INPUT;
}

static const char *shortcut_key(int direction)
{
    return direction==XUI_FLOW_PORT_OUTPUT ? "outputs" : "inputs";
}

static int opposite_direction(int direction)
{
    return direction==XUI_FLOW_PORT_OUTPUT ? XUI_FLOW_PORT_INPUT : XUI_FLOW_PORT_OUTPUT;
}

static int list_has_port(const xvalue *list,const char *id,size_t skip)
{
    for (size_t i=0;i<xrtValueCount(list);++i) {
        xstrview name;
        if (i!=skip && xrtValueGetString(xrtValueArrayAt(list,i),&name) && !strcmp(name.Data,id)) return 1;
    }
    return 0;
}

static int type_port_matches(const xvalue *port,const char *type,int direction,const char *id)
{
    return referenced(port,"type",type) && referenced(port,"id",id) &&
        (direction<0 || (int)uidGraphNumber(port,"direction",0)==direction);
}

static int type_has_port(const xvalue *ports,const char *type,int direction,const char *id)
{
    for (size_t i=0;i<xrtValueCount(ports);++i)
        if (type_port_matches(xrtValueArrayAt(ports,i),type,direction,id)) return 1;
    return 0;
}

static int shortcut_name_available(const xide_form_graph_view *view,const xvalue *row,const char *key,
                                   const xvalue *list,const char *id,size_t skip)
{
    const char *other=shortcut_key(opposite_direction(shortcut_direction(key)));
    return *id && !list_has_port(list,id,skip) && !list_has_port(uidGraphField(row,other),id,SIZE_MAX) &&
        !type_has_port(view->rows[UID_GRAPH_TYPE_PORTS],uidGraphText(row,"id",""),-1,id);
}

static int rename_shortcut(xide_form_graph_view *view,const xvalue *row,const char *key,
                           xvalue *list,size_t index,const char *next)
{
    xstrview previous={0};
    (void)xrtValueGetString(xrtValueArrayAt(list,index),&previous);
    if (previous.Size && !strcmp(previous.Data,next)) return UID_OK;
    if (!shortcut_name_available(view,row,key,list,next,index)) return UID_CONFLICT;
    /* An imported duplicate still defines the old port after this item changes. */
    if (!previous.Size || list_has_port(list,previous.Data,index))
        return xrtValueArraySetNew(list,index,text_value(next)) ? UID_OK : UID_ERROR;

    const char *type=uidGraphText(row,"id","");
    const int direction=shortcut_direction(key);
    const int parts[]={UID_GRAPH_TYPES,UID_GRAPH_TYPE_PORTS,UID_GRAPH_EDGES};
    xide_form_graph_view draft=*view;
    size_t copied=0;
    int result=UID_OK;
    /* Install the renamed port and its references together, including on allocation failure. */
    for (;copied<sizeof(parts)/sizeof(parts[0]);++copied) {
        const int part=parts[copied];
        draft.rows[part]=xrtValueDeepClone(view->rows[part]);
        if (!draft.rows[part]) {
            result=UID_ERROR;
            break;
        }
    }
    if (!result) {
        result=rewrite_type_port(&draft,type,direction,previous.Data,next);
        xvalue *ports=draft.rows[UID_GRAPH_TYPE_PORTS];
        for (size_t i=0;!result && i<xrtValueCount(ports);++i) {
            xvalue *port=xrtValueArrayAt(ports,i);
            if (!type_port_matches(port,type,direction,previous.Data)) continue;
            result=uidGraphSetField(port,"id",text_value(next));
            draft.changed|=1u<<UID_GRAPH_TYPE_PORTS;
        }
    }
    for (size_t i=0;i<copied;++i) {
        const int part=parts[i];
        if (result) xrtValueRelease(draft.rows[part]);
        else {
            xrtValueRelease(view->rows[part]);
            view->rows[part]=draft.rows[part];
        }
    }
    if (!result) view->changed=draft.changed;
    return result;
}

static int update_references(xide_form_graph_view *view,const xvalue *row,const char *previous,const char *next)
{
    if (!*previous || (next && !strcmp(previous,next))) return UID_OK;
    if (view->part==UID_GRAPH_NODES) return rewrite_node_references(view,previous,next);
    if (view->part==UID_GRAPH_PORTS) {
        const char *owner=uidGraphText(row,"node","");
        TRY(rewrite_references(view,UID_GRAPH_EDGES,"fromPort",previous,next,"fromNode",owner));
        return rewrite_references(view,UID_GRAPH_EDGES,"toPort",previous,next,"toNode",owner);
    }
    if (view->part==UID_GRAPH_EDGES) {
        TRY(rewrite_references(view,UID_GRAPH_DIAGNOSTICS,"edge",previous,next ? next : "",NULL,NULL));
        return selected_id(view,1,previous,next ? next : "");
    }
    if (view->part==UID_GRAPH_TYPES) {
        if (!next) {
            const xvalue *nodes=view->rows[UID_GRAPH_NODES];
            for (size_t i=0;i<xrtValueCount(nodes);++i) {
                const xvalue *node=xrtValueArrayAt(nodes,i);
                if (referenced(node,"type",previous)) TRY(rewrite_node_references(view,uidGraphText(node,"id",""),NULL));
            }
        }
        TRY(rewrite_references(view,UID_GRAPH_TYPE_PORTS,"type",previous,next,NULL,NULL));
        TRY(rewrite_references(view,UID_GRAPH_CONFIG_FIELDS,"type",previous,next,NULL,NULL));
        return rewrite_references(view,UID_GRAPH_NODES,"type",previous,next,NULL,NULL);
    }
    if (view->part==UID_GRAPH_TYPE_PORTS)
        return rewrite_type_port(view,uidGraphText(row,"type",""),(int)uidGraphNumber(row,"direction",0),previous,next);
    if (view->part==UID_GRAPH_CONFIG_FIELDS) {
        const char *type=uidGraphText(row,"type","");
        const xvalue *nodes=view->rows[UID_GRAPH_NODES];
        for (size_t i=0;i<xrtValueCount(nodes);++i) {
            const xvalue *node=xrtValueArrayAt(nodes,i);
            if (referenced(node,"type",type))
                TRY(rewrite_references(view,UID_GRAPH_CONFIGS,"key",previous,next,"node",uidGraphText(node,"id","")));
        }
        xvalue *fields=view->rows[UID_GRAPH_CONFIG_FIELDS];
        for (size_t i=0;i<xrtValueCount(fields);++i) {
            const xvalue *field=xrtValueArrayAt(fields,i);
            if (!referenced(field,"type",type)) continue;
            int changed=0;
            TRY(rewrite_list((xvalue*)uidGraphField(field,"children"),previous,next,&changed));
        }
    }
    return UID_OK;
}

static int unique_row(xide_form_graph_view *view,const xvalue *exclude,const char *id,const char *owner)
{
    if (!*id) return 0;
    const uid_graph_part *schema=uidGraphPart(view->part);
    xvalue *rows=view->rows[view->part];
    for (size_t i=0;i<xrtValueCount(rows);++i) {
        const xvalue *row=xrtValueArrayAt(rows,i);
        if (row!=exclude && referenced(row,schema->fields[schema->identity].id,id) &&
            (!owner || referenced(row,owner_key(view->part),owner))) return 0;
    }
    return 1;
}

static int type_port_is_connected(const xide_form_graph_view *view,const char *type,int direction,const char *id)
{
    const xvalue *edges=view->rows[UID_GRAPH_EDGES];
    const char *port_key=direction==XUI_FLOW_PORT_OUTPUT ? "fromPort" : "toPort";
    const char *node_key=direction==XUI_FLOW_PORT_OUTPUT ? "fromNode" : "toNode";
    for (size_t i=0;i<xrtValueCount(edges);++i) {
        const xvalue *edge=xrtValueArrayAt(edges,i);
        if (!referenced(edge,port_key,id)) continue;
        const xvalue *node=row_by_id(view->rows[UID_GRAPH_NODES],uidGraphText(edge,node_key,""));
        if (referenced(node,"type",type)) return 1;
    }
    return 0;
}

static const char *type_port_issue(xide_form_graph_view *view,const xvalue *row,const char *type,
                                   int direction,const char *id)
{
    if (direction!=XUI_FLOW_PORT_INPUT && direction!=XUI_FLOW_PORT_OUTPUT) return "请选择端口方向。";
    const xvalue *definition=row_by_id(view->rows[UID_GRAPH_TYPES],type);
    if (!*type || !definition) return "请选择有效的节点类型。";
    const char *old_type=uidGraphText(row,"type","");
    const char *old_id=uidGraphText(row,"id","");
    const int old_direction=(int)uidGraphNumber(row,"direction",0);
    const int same_type=!strcmp(type,old_type),same_id=!strcmp(id,old_id);
    if (same_type && same_id && direction==old_direction) return NULL;
    if ((!same_type || direction!=old_direction) && type_port_is_connected(view,old_type,old_direction,old_id))
        return "该端口已有连线。请先移除相关连线，再更改节点类型或方向。";
    const int moving_own_shortcut=same_type && same_id && direction!=old_direction;
    if (!unique_row(view,row,id,type) || (!moving_own_shortcut &&
        list_has_port(uidGraphField(definition,shortcut_key(opposite_direction(direction))),id,SIZE_MAX)))
        return "同一节点类型的输入和输出端口必须使用不同的非空 ID。";
    return NULL;
}

static int relocate_type_port(xide_form_graph_view *view,xvalue *port,const char *type,int direction)
{
    const char *id=uidGraphText(port,"id","");
    if (type_port_issue(view,port,type,direction,id)) return UID_CONFLICT;
    const char *old_type=uidGraphText(port,"type","");
    const int old_direction=(int)uidGraphNumber(port,"direction",0);
    const int moved_type=strcmp(type,old_type)!=0;
    if (!moved_type && direction==old_direction) return UID_OK;
    const char *old_key=shortcut_key(old_direction);
    xvalue *types=view->rows[UID_GRAPH_TYPES];
    const xvalue *definition=row_by_id(types,old_type);
    xvalue *updated=NULL;
    int result=UID_OK;
    if (list_has_port(uidGraphField(definition,old_key),id,SIZE_MAX)) {
        updated=xrtValueDeepClone(types);
        if (!updated) return UID_ERROR;
        xvalue *old_row=row_by_id(updated,old_type),*new_row=row_by_id(updated,type);
        const char *new_key=shortcut_key(direction);
        int removed=0;
        result=rewrite_list((xvalue*)uidGraphField(old_row,old_key),id,NULL,&removed);
        xvalue *new_list=(xvalue*)uidGraphField(new_row,new_key);
        if (!result && (!new_list || xrtValueType(new_list)==XVALUE_NULL)) {
            result=uidGraphSetField(new_row,new_key,xrtValueArray());
            new_list=(xvalue*)uidGraphField(new_row,new_key);
        }
        if (!result && !list_has_port(new_list,id,SIZE_MAX) &&
            !xrtValueArrayAppendNew(new_list,text_value(id))) result=UID_ERROR;
    }
    if (!result) result=moved_type ? uidGraphSetField(port,"type",text_value(type))
        : uidGraphSetField(port,"direction",xrtValueInt(direction));
    if (!result && updated) {
        view->rows[UID_GRAPH_TYPES]=updated;
        view->changed|=1u<<UID_GRAPH_TYPES;
        xrtValueRelease(types);
    } else xrtValueRelease(updated);
    return result;
}

static int scalar_enum(const uid_graph_field *field,const char *text)
{
    if (atoi(field->initial)<0 && !strcmp(text,"使用默认走线")) return -1;
    for (int i=0;i<field->choice_count;++i)
        if (!strcmp(text,field->choices[i])) return i;
    char *end;
    long index=strtol(text,&end,10);
    int minimum=atoi(field->initial)<0 ? -1 : 0;
    return end!=text && !*end && index>=minimum && index<field->choice_count ? (int)index : -2;
}

static xvalue *scalar_input(const char *text,int kind)
{
    char *end;
    if (kind==CONFIG_INTEGER) {
        errno=0;
        intmax_t value=strtoimax(text,&end,10);
        return errno || end==text || *end ? NULL : xrtValueInt(value);
    }
    if (kind==CONFIG_NUMBER) {
        double value=strtod(text,&end);
        return end==text || *end || !isfinite(value) ? NULL : xrtValueFloat(value);
    }
    if (kind==CONFIG_BOOLEAN) return xrtValueBool(!strcmp(text,"true"));
    return text_value(text);
}

static int edit_config(xvalue *row,const char *key,const char *text)
{
    xvalue *value=(xvalue*)uidGraphField(row,"value");
    if (!strcmp(key,"value")) {
        if (configure_type(value)>CONFIG_BOOLEAN) return UID_INVALID;
        xvalue *updated=scalar_input(text,configure_type(value));
        return updated ? uidGraphSetField(row,key,updated) : UID_INVALID;
    }
    if (!value) return UID_INVALID;
    size_t index=(size_t)strtoul(key+(!strncmp(key,"item.",5) ? 5 : 7),NULL,10);
    if (index>=xrtValueCount(value)) return UID_INVALID;
    if (!strncmp(key,"item.",5)) {
        xvalue *item=scalar_input(text,configure_type(xrtValueArrayAt(value,index)));
        return item && xrtValueArraySetNew(value,index,item) ? UID_OK : UID_INVALID;
    }
    xstrview member;
    const xvalue *current=xrtValueObjectAt(value,index,&member);
    xvalue *item=scalar_input(text,configure_type(current));
    return item && xrtValueObjectSetNew(value,member,item) ? UID_OK : UID_INVALID;
}

static int update_field(xide_form_graph_view *view,xvalue *row,const char *key,const char *text)
{
    const uid_graph_part *schema=uidGraphPart(view->part);
    if (has_value_kind(view->part) && (!strcmp(key,"value") || !strncmp(key,"item.",5) || !strncmp(key,"member.",7)))
        return edit_config(row,key,text);
    for (int i=0;i<schema->count;++i) {
        const uid_graph_field *field=&schema->fields[i];
        size_t prefix=strlen(field->id);
        if (field->kind==UID_GRAPH_LIST && !strncmp(field->id,key,prefix) && key[prefix]=='.') {
            xvalue *list=(xvalue*)uidGraphField(row,field->id);
            const size_t index=(size_t)strtoul(key+prefix+1,NULL,10);
            if (!list || xrtValueType(list)!=XVALUE_ARRAY || index>=xrtValueCount(list)) return UID_INVALID;
            if (view->part==UID_GRAPH_TYPES) return rename_shortcut(view,row,field->id,list,index,text);
            return xrtValueArraySetNew(list,index,text_value(text)) ? UID_OK : UID_ERROR;
        }
        if (strcmp(field->id,key)) continue;
        if (view->part==UID_GRAPH_TYPE_PORTS) {
            const char *owner=uidGraphText(row,"type","");
            int direction=(int)uidGraphNumber(row,"direction",0);
            if (!strcmp(key,"type")) return relocate_type_port(view,row,text,direction);
            if (!strcmp(key,"direction")) return relocate_type_port(view,row,owner,scalar_enum(field,text));
            if (!strcmp(key,"id") && type_port_issue(view,row,owner,direction,text)) return UID_CONFLICT;
        }
        if (i==schema->identity && view->part!=UID_GRAPH_DIAGNOSTICS) {
            const char *owner_field=owner_key(view->part);
            const char *owner=owner_field ? uidGraphText(row,owner_field,"") : NULL;
            if (!unique_row(view,row,text,owner)) return UID_CONFLICT;
            TRY(update_references(view,row,uidGraphText(row,key,""),text));
        }
        if (!strcmp(key,"node") && view->part==UID_GRAPH_PORTS) {
            const char *id=uidGraphText(row,"id","");
            const char *owner=uidGraphText(row,"node","");
            if (!unique_row(view,row,id,text)) return UID_CONFLICT;
            TRY(rewrite_references(view,UID_GRAPH_EDGES,"fromNode",owner,text,"fromPort",id));
            TRY(rewrite_references(view,UID_GRAPH_EDGES,"toNode",owner,text,"toPort",id));
        }
        xvalue *value;
        if (field->kind==UID_GRAPH_ENUM) {
            int selected=scalar_enum(field,text);
            if (selected==-2) return UID_INVALID;
            value=xrtValueInt(selected);
        } else {
            int kind=field->kind==UID_GRAPH_NUMBER || field->kind==UID_GRAPH_OPTIONAL_NUMBER ? CONFIG_NUMBER
                : field->kind==UID_GRAPH_BOOLEAN ? CONFIG_BOOLEAN : CONFIG_TEXT;
            value=field->kind==UID_GRAPH_OPTIONAL_NUMBER && !*text ? xrtValueRetain(xrtValueNull()) : scalar_input(text,kind);
        }
        return value ? uidGraphSetField(row,key,value) : UID_INVALID;
    }
    return UID_INVALID;
}

static const char *detailed_port_validation(xide_form_graph_view *view,const xvalue *row,const char *key,const char *text)
{
    const char *owner=uidGraphText(row,"type","");
    const char *id=uidGraphText(row,"id","");
    int direction=(int)uidGraphNumber(row,"direction",0);
    if (!strcmp(key,"type")) owner=text;
    else if (!strcmp(key,"id")) id=text;
    else if (!strcmp(key,"direction")) {
        const uid_graph_part *schema=uidGraphPart(UID_GRAPH_TYPE_PORTS);
        for (int i=0;i<schema->count;++i)
            if (!strcmp(schema->fields[i].id,key)) direction=scalar_enum(&schema->fields[i],text);
    } else return NULL;
    return type_port_issue(view,row,owner,direction,id);
}

static int validate_field(xui_widget widget,int property,const char *key,const char *text,int type,void *user)
{
    (void)widget;
    (void)property;
    (void)type;
    xide_form_graph_view *view=user;
    const xvalue *row=selected_row(view);
    if (view->syncing || !row) return 1;
    if (view->part==UID_GRAPH_TYPE_PORTS) {
        const char *message=detailed_port_validation(view,row,key,text);
        if (!message) return 1;
        status(view,message);
        return 0;
    }
    if (view->part!=UID_GRAPH_TYPES) return 1;
    const char *collection="inputs";
    int index=property_item(key,collection);
    if (index<0) {
        collection="outputs";
        index=property_item(key,collection);
    }
    if (index<0) return 1;
    const xvalue *list=uidGraphField(row,collection);
    xstrview previous;
    if ((xrtValueGetString(xrtValueArrayAt(list,(size_t)index),&previous) && !strcmp(previous.Data,text)) ||
        shortcut_name_available(view,row,collection,list,text,(size_t)index)) return 1;
    status(view,"同一节点类型的输入和输出端口必须使用不同的非空 ID。");
    return 0;
}

static void edit_field(xui_widget widget,int property,const char *key,const char *text,int type,void *user)
{
    (void)widget;
    (void)property;
    (void)type;
    xide_form_graph_view *view=user;
    xvalue *row=selected_row(view);
    if (view->syncing || !row) return;
    int result=update_field(view,row,key,text);
    if (!result) {
        view->changed|=1u<<view->part;
        (void)xuiWidgetInvalidate(view->list,XUI_WIDGET_DIRTY_CACHE|XUI_WIDGET_DIRTY_RENDER);
        if (view->part==UID_GRAPH_EDGES && (!strcmp(key,"fromNode") || !strcmp(key,"toNode"))) {
            const char *port=!strcmp(key,"fromNode") ? "fromPort" : "toPort";
            int property=xuiPropertyGridFindProperty(view->detail,port),selected=-1;
            const char *items[XUI_PROPERTY_GRID_OPTION_CAPACITY];
            int count=reference_options(view,row,port,items,&selected);
            if (property>=0 && count>0) (void)set_reference_options(view->detail,property,items,count,selected);
        }
        result=preview(view);
    }
    status(view,result ? "该值无效或 ID 重复，请检查后重试。" : "");
}

static void select_row(xui_widget list,int index,void *user)
{
    (void)list;
    xide_form_graph_view *view=user;
    if (view->syncing || index==view->index || !finish_edit(view)) return;
    view->index=index;
    view->item_index=-1;
    view->syncing=1;
    int result=xuiListViewSetSelected(view->list,index);
    if (!result) result=fields(view);
    if (!result) result=highlight(view);
    view->syncing=0;
    status(view,result ? "无法选中该条目。" : "");
}

static int pick_row(xui_widget widget,const xui_event_t *event,void *user)
{
    if (event->iPhase!=XUI_EVENT_PHASE_TARGET || event->iButton!=XUI_POINTER_BUTTON_LEFT) return XUI_OK;
    xide_form_graph_view *view=user;
    xui_flow_hit_t hit={.iSize=sizeof(hit)};
    xui_flow_graph graph=xuiFlowGraphWidgetGetGraph(widget);
    if (!graph || xuiFlowGraphWidgetHitTest(widget,event->fX,event->fY,&hit)) return XUI_OK;
    xui_flow_node_info_t node={.iSize=sizeof(node)};
    xui_flow_port_info_t port={.iSize=sizeof(port)};
    xui_flow_edge_info_t edge={.iSize=sizeof(edge)};
    if (hit.iType==XUI_FLOW_HIT_NODE || hit.iType==XUI_FLOW_HIT_PORT) {
        if (xuiFlowGraphGetNode(graph,hit.iNode,&node)) return XUI_EVENT_DISPATCH_STOP;
    }
    if (hit.iType==XUI_FLOW_HIT_PORT && xuiFlowGraphGetPort(graph,hit.iNode,hit.iPort,&port)) return XUI_EVENT_DISPATCH_STOP;
    if (hit.iType==XUI_FLOW_HIT_EDGE && xuiFlowGraphGetEdge(graph,hit.iEdge,&edge)) return XUI_EVENT_DISPATCH_STOP;
    xvalue *rows=view->rows[view->part];
    for (size_t i=0;i<xrtValueCount(rows);++i) {
        const xvalue *row=xrtValueArrayAt(rows,i);
        const char *node_field=view->part==UID_GRAPH_NODES ? "id" : "node";
        const char *edge_field=view->part==UID_GRAPH_EDGES ? "id" : "edge";
        if (node.sId && referenced(row,node_field,node.sId) &&
            (!port.sId || view->part!=UID_GRAPH_PORTS || referenced(row,"id",port.sId))) {
            select_row(view->list,(int)i,view);
            break;
        }
        if (edge.sId && referenced(row,edge_field,edge.sId)) {
            select_row(view->list,(int)i,view);
            break;
        }
        if (view->workflow && node.sType && (view->part==UID_GRAPH_TYPES || view->part==UID_GRAPH_TYPE_PORTS ||
                                            view->part==UID_GRAPH_CONFIG_FIELDS) &&
            referenced(row,view->part==UID_GRAPH_TYPES ? "id" : "type",node.sType) &&
            (view->part!=UID_GRAPH_TYPE_PORTS || !port.sId || referenced(row,"id",port.sId))) {
            select_row(view->list,(int)i,view);
            break;
        }
    }
    return XUI_EVENT_DISPATCH_STOP;
}

static int append_row(xide_form_graph_view *view)
{
    const uid_graph_part *schema=uidGraphPart(view->part);
    const char *const prefixes[]={"node","port","field","edge","diagnostic","type","port","field","variable"};
    const char *owner_field=owner_key(view->part);
    const int needs_type=view->workflow && view->part==UID_GRAPH_NODES;
    const xvalue *owners=needs_type || (owner_field && !strcmp(owner_field,"type"))
        ? view->rows[UID_GRAPH_TYPES] : view->rows[UID_GRAPH_NODES];
    const char *owner=owner_field || needs_type ? uidGraphText(xrtValueCount(owners) ? xrtValueArrayAt(owners,0) : NULL,"id","") : NULL;
    if (owner && !*owner) return UID_CONFLICT;
    xvalue *row=xrtValueObject();
    if (!row) return UID_ERROR;
    const xvalue *definition=view->part==UID_GRAPH_TYPE_PORTS ? row_by_id(view->rows[UID_GRAPH_TYPES],owner) : NULL;
    char id[48];
    for (size_t suffix=1;;++suffix) {
        snprintf(id,sizeof(id),"%s%zu",prefixes[view->part],suffix);
        if (unique_row(view,NULL,id,owner_field ? owner : NULL) &&
            (!definition || (!list_has_port(uidGraphField(definition,"inputs"),id,SIZE_MAX) &&
                             !list_has_port(uidGraphField(definition,"outputs"),id,SIZE_MAX)))) break;
    }
    if (view->part==UID_GRAPH_DIAGNOSTICS) snprintf(id,sizeof(id),"%s","新诊断");
    int result=uidGraphSetField(row,schema->fields[schema->identity].id,text_value(id));
    if (!result && owner) result=uidGraphSetField(row,needs_type ? "type" : owner_field,text_value(owner));
    if (!result && view->part==UID_GRAPH_CONFIGS) result=uidGraphSetField(row,"value",text_value(""));
    if (!result && view->part==UID_GRAPH_NODES) {
        float offset=(float)xrtValueCount(view->rows[UID_GRAPH_NODES])*24;
        result=uidGraphSetField(row,"x",xrtValueFloat(40+offset));
        if (!result) result=uidGraphSetField(row,"y",xrtValueFloat(40+offset));
    }
    if (!result && !xrtValueArrayAppend(view->rows[view->part],row)) result=UID_ERROR;
    xrtValueRelease(row);
    if (!result) view->index=(int)xrtValueCount(view->rows[view->part])-1;
    return result;
}

static int prepare_shortcut_removal(xide_form_graph_view *view,const xvalue *row,const char *key,
                                    const xvalue *items,int index) {
    xstrview name;
    if (!xrtValueGetString(xrtValueArrayAt(items,(size_t)index),&name) || !name.Size) return UID_OK;
    const char *type=uidGraphText(row,"id","");
    int direction=shortcut_direction(key);
    if (type_has_port(view->rows[UID_GRAPH_TYPE_PORTS],type,direction,name.Data) ||
        list_has_port(items,name.Data,(size_t)index)) return UID_OK;
    return rewrite_type_edges(view,type,direction,name.Data,NULL);
}

static int list_action(xide_form_graph_view *view,xui_widget widget,xvalue *row) {
    const char *key=list_key(view);
    xvalue *list=(xvalue*)uidGraphField(row,key);
    if ((!list || xrtValueType(list)!=XVALUE_ARRAY) && widget==view->add_item && strcmp(key,"value")) {
        TRY(uidGraphSetField(row,key,xrtValueArray()));
        list=(xvalue*)uidGraphField(row,key);
    }
    if (!list || xrtValueType(list)!=XVALUE_ARRAY) return UID_INVALID;
    const int count=(int)xrtValueCount(list), index=view->item_index;
    if (widget==view->add_item) {
        char initial[32]="";
        if (view->part==UID_GRAPH_TYPES) {
            strcpy(initial,"port");
            for (size_t suffix=2;!shortcut_name_available(view,row,key,list,initial,SIZE_MAX);++suffix)
                snprintf(initial,sizeof(initial),"port%zu",suffix);
        }
        if (!xrtValueArrayAppendNew(list,text_value(initial))) return UID_ERROR;
        view->item_index=count;
    } else if (index<0 || index>=count) {
        return UID_INVALID;
    } else if (widget==view->remove_item) {
        if (view->part==UID_GRAPH_TYPES) TRY(prepare_shortcut_removal(view,row,key,list,index));
        if (!xrtValueArrayRemove(list,(size_t)index,1)) return UID_ERROR;
        if (index==count-1) --view->item_index;
    } else {
        int next=index+(widget==view->move_item_up ? -1 : 1);
        if (next<0 || next>=count || !xrtValueArraySwap(list,(size_t)index,(size_t)next)) return UID_INVALID;
        view->item_index=next;
    }
    return UID_OK;
}

static void row_action(xui_widget widget,void *user)
{
    xide_form_graph_view *view=user;
    if (!finish_edit(view)) return;
    xvalue *row=selected_row(view);
    int result=UID_OK;
    if (widget==view->add) {
        result=append_row(view);
        if (!result) view->item_index=-1;
    } else if (!row) return;
    else if (widget==view->remove) {
        const uid_graph_part *schema=uidGraphPart(view->part);
        result=update_references(view,row,uidGraphText(row,schema->fields[schema->identity].id,""),NULL);
        if (!result && !xrtValueArrayRemove(view->rows[view->part],(size_t)view->index,1)) result=UID_ERROR;
        if (!result) view->item_index=-1;
    } else result=list_action(view,widget,row);
    if (result) status(view,"无法修改条目。添加端口或配置前，请先创建节点。");
    else {
        view->changed|=1u<<view->part;
        refresh(view);
    }
}

static void select_collection(xui_widget widget,int index,int value,void *user)
{
    (void)widget;
    (void)index;
    (void)value;
    xide_form_graph_view *view=user;
    if (!view->syncing) {
        view->item_index=-1;
        (void)xuiPropertyGridSetSelected(view->detail,-1);
        (void)list_buttons(view,selected_row(view));
    }
}

static void select_list_item(xui_widget widget,int property,const char *key,void *user)
{
    (void)widget; (void)property;
    xide_form_graph_view *view=user;
    if (view->syncing || !view->add_item) return;
    const int count=view->collection ? (view->part==UID_GRAPH_TYPES ? 2 : 3) : 1;
    view->item_index=-1;
    for (int i=0;i<count;++i) {
        int index=property_item(key,list_key_at(view,i));
        if (index<0) continue;
        view->item_index=index;
        if (view->collection && i!=xuiComboBoxGetSelected(view->collection)) {
            view->syncing=1;
            (void)xuiComboBoxSetSelected(view->collection,i);
            view->syncing=0;
        }
        break;
    }
    (void)list_buttons(view,selected_row(view));
}

static void set_kind(xui_widget widget,int index,int value,void *user)
{
    (void)widget;
    (void)value;
    xide_form_graph_view *view=user;
    xvalue *row=selected_row(view);
    if (view->syncing || !row || !finish_edit(view) || configure_type(uidGraphField(row,"value"))==index) return;
    xvalue *initial;
    switch (index) {
    case CONFIG_INTEGER: initial=xrtValueInt(0); break;
    case CONFIG_NUMBER: initial=xrtValueFloat(0); break;
    case CONFIG_BOOLEAN: initial=xrtValueBool(false); break;
    case CONFIG_LIST: initial=xrtValueArray(); break;
    case CONFIG_NULL: initial=xrtValueRetain(xrtValueNull()); break;
    case CONFIG_OBJECT: initial=xrtValueObject(); break;
    default: initial=text_value(""); break;
    }
    if (uidGraphSetField(row,"value",initial)) status(view,"无法切换值类型。");
    else {
        view->item_index=-1;
        view->changed|=1u<<view->part;
        refresh(view);
    }
}

static void cancel(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_graph_view *view=user;
    (void)xideDialogSetOpen(view->window,0);
}

static void apply(xui_widget widget,void *user)
{
    xide_form_graph_view *view=user;
    if (!finish_edit(view)) return;
    if (!uidAcceptResult(view->doc,view->identity,view->revision)) {
        status(view,"窗体已更新，请重新打开属性表单。");
        return;
    }
    xui_flow_graph graph=NULL;
    xui_workflow workflow=NULL;
    int result=view->workflow ? uidWorkflowBuild(view->doc,view->node,view->rows,1,&workflow)
                              : uidGraphBuild(view->doc,view->node,view->rows,1,&graph);
    if (workflow) graph=xuiWorkflowGetGraph(workflow);
    if (!result && (size_t)xuiFlowGraphGetEdgeCount(graph)!=xrtValueCount(view->rows[UID_GRAPH_EDGES])) {
        result=UID_INVALID;
    }
    for (int part=UID_GRAPH_PORTS;!result && part<=UID_GRAPH_CONFIGS;++part) {
        const xvalue *rows=view->rows[part];
        for (size_t i=0;rows && i<xrtValueCount(rows);++i) {
            const xvalue *row=xrtValueArrayAt(rows,i);
            if (xuiFlowGraphFindNode(graph,uidGraphText(row,"node",""))<0) { result=UID_INVALID; break; }
        }
    }
    for (int part=UID_GRAPH_TYPE_PORTS;workflow && !result && part<=UID_GRAPH_CONFIG_FIELDS;++part) {
        const xvalue *rows=view->rows[part];
        for (size_t i=0;rows && i<xrtValueCount(rows);++i) {
            if (xuiWorkflowFindNodeType(workflow,uidGraphText(xrtValueArrayAt(rows,i),"type",""))<0) {
                result=UID_INVALID;
                break;
            }
        }
    }
    if (workflow) xuiWorkflowDestroy(workflow);
    else if (graph) xuiFlowGraphDestroy(graph);
    if (!result) result=uidGraphStore(view->doc,view->node,view->rows,view->changed,
        view->selection_changed&1u ? view->selected_node : NULL,view->selection_changed&2u ? view->selected_edge : NULL);
    if (result) status(view,"请检查当前位置、节点 ID 和连线端点。");
    else cancel(widget,user);
}

static int button(xide_form_graph_view *view,xui_widget *out,const char *label,xui_widget_action_proc action)
{
    const xui_button_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.sText=label};
    TRY(xuiButtonCreate(view->app->context,out,&desc));
    return xuiButtonSetClick(*out,action,view);
}

static int build(xide_form_graph_view *view,xui_widget focus,int initialList)
{
    const uid_graph_part *schema=uidGraphPart(view->part);
    TRY(xideDialogCreate(view->app,&view->window,schema->label,1000,720,14));
    TRY(xideDialogSetCancel(view->window,cancel,view));
    TRY(xideDialogFormBegin(view->window,942,652));
    TRY(uidGraphCreateWidget(view->doc,view->node,view->app->context,&view->preview));
    view->canvas=uidGraphCanvas(view->preview,view->workflow);
    if (!view->canvas) return UID_ERROR;
    TRY(xuiWidgetSetAccessibleName(view->canvas,view->workflow ? "工作流原生预览" : "流程图原生预览"));
    TRY(xuiWidgetSetEventHandler(view->canvas,XUI_EVENT_POINTER_DOWN,pick_row,view));
    TRY(xideDialogFormBlock(view->window,view->preview,238,1));
    const xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=view->app->uiFont};
    TRY(xuiListViewCreate(view->app->context,&view->list,&list));
    TRY(xuiWidgetSetAccessibleName(view->list,"条目列表"));
    TRY(xuiListViewSetSelect(view->list,select_row,view));
    const xui_property_grid_desc_t details={.iSize=sizeof(details),.pFont=view->app->uiFont};
    TRY(xuiPropertyGridCreate(view->app->context,&view->detail,&details));
    TRY(xuiPropertyGridSetEditMode(view->detail,XUI_TABLE_GRID_EDIT_QUICK));
    TRY(xuiPropertyGridSetValidate(view->detail,validate_field,view));
    TRY(xuiPropertyGridSetChange(view->detail,edit_field,view));
    TRY(xuiPropertyGridSetSelect(view->detail,select_list_item,view));
    const xui_widget content[]={view->list,view->detail};
    int values=has_value_kind(view->part);
    int extra_lists=view->part==UID_GRAPH_TYPES || view->part==UID_GRAPH_CONFIG_FIELDS;
    TRY(xideDialogFormRow(view->window,content,2,values && extra_lists ? 195 : values || extra_lists ? 230 : 294,1));
    if (values) {
        const xui_combobox_desc_t kinds={.iSize=sizeof(kinds),.pFont=view->app->uiFont};
        TRY(xuiComboBoxCreate(view->app->context,&view->kind,&kinds));
        TRY(xuiComboBoxSetItems(view->kind,config_kinds,(int)(sizeof(config_kinds)/sizeof(*config_kinds))));
        TRY(xuiComboBoxSetSelect(view->kind,set_kind,view));
        TRY(xideDialogFormField(view->window,"配置值类型",view->kind,NULL,NULL));
    }
    if (extra_lists) {
        const xui_combobox_desc_t lists={.iSize=sizeof(lists),.pFont=view->app->uiFont};
        const char *ports[]={"输入端口","输出端口"},*schema_lists[]={"选项","子字段","默认值列表"};
        TRY(xuiComboBoxCreate(view->app->context,&view->collection,&lists));
        TRY(xuiComboBoxSetItems(view->collection,view->part==UID_GRAPH_TYPES ? ports : schema_lists,
                               view->part==UID_GRAPH_TYPES ? 2 : 3));
        TRY(xuiComboBoxSetSelected(view->collection,initialList));
        TRY(xuiComboBoxSetSelect(view->collection,select_collection,view));
        TRY(xideDialogFormField(view->window,"编辑列表",view->collection,NULL,NULL));
    }
    if (values || extra_lists) {
        TRY(button(view,&view->add_item,"添加列表项",row_action));
        TRY(button(view,&view->move_item_up,"上移",row_action));
        TRY(button(view,&view->move_item_down,"下移",row_action));
        TRY(button(view,&view->remove_item,"删除所选项",row_action));
        const xui_widget items[]={view->add_item,view->move_item_up,view->move_item_down,view->remove_item};
        TRY(xideDialogFormRow(view->window,items,4,30,0));
    }
    TRY(button(view,&view->add,"添加条目",row_action));
    TRY(button(view,&view->remove,"删除条目",row_action));
    const xui_widget row_buttons[]={view->add,view->remove};
    TRY(xideDialogFormRow(view->window,row_buttons,2,30,0));
    const xui_label_desc_t note={.iSize=sizeof(note),.pFont=view->app->uiFont};
    TRY(xuiLabelCreate(view->app->context,&view->note,&note));
    TRY(xideDialogFormBlock(view->window,view->note,24,0));
    TRY(button(view,&view->cancel,"取消",cancel));
    TRY(button(view,&view->apply,"应用",apply));
    const xui_widget buttons[]={view->cancel,view->apply};
    TRY(xideDialogFormActions(view->window,buttons,2));
    TRY(xideDialogFormEnd(view->window));
    refresh(view);
    TRY(xideDialogSetFocusRestore(view->window,focus));
    return xideDialogSetOpen(view->window,1);
}

static int item_index(const xide_form_graph_view *view,int part,const char *id,const char *owner)
{
    const uid_graph_part *schema=uidGraphPart(part);
    const char *key=owner_key(part);
    const xvalue *rows=view->rows[part];
    for (size_t i=0;i<xrtValueCount(rows);++i) {
        const xvalue *row=xrtValueArrayAt(rows,i);
        if (referenced(row,schema->fields[schema->identity].id,id) && (!owner || (key && referenced(row,key,owner))))
            return (int)i;
    }
    return -1;
}

static int select_shorthand_port(xide_form_graph_view *view,const char *id)
{
    const xvalue *type=selected_row(view);
    const char *const keys[]={"inputs","outputs"};
    for (int group=0;group<2;++group) {
        const xvalue *ports=uidGraphField(type,keys[group]);
        for (size_t i=0;i<xrtValueCount(ports);++i) {
            xstrview name;
            if (xrtValueGetString(xrtValueArrayAt(ports,i),&name) && !strcmp(name.Data,id)) {
                view->item_index=(int)i;
                return group;
            }
        }
    }
    return 0;
}

int xideFormGraphViewOpen(xide_form_graph_view **owner,xide_app *app,uid_document *doc,uid_id node,int part,xui_widget focus,
                          const char *itemId,const char *itemOwner)
{
    if (!uidGraphPart(part)) return UID_INVALID;
    if (xideFormGraphViewIsOpen(*owner)) return UID_BUSY;
    xideFormGraphViewDestroy(*owner);
    *owner=NULL;
    xide_form_graph_view *view=calloc(1,sizeof(*view));
    if (!view) return UID_ERROR;
    view->app=app;
    view->doc=doc;
    view->node=node;
    view->part=part;
    view->item_index=-1;
    uid_node_info info;
    if (uidNodeGet(doc,node,&info)==UID_OK) view->workflow=uidGraphIsWorkflow(info.type);
    view->identity=uidDocumentId(doc);
    view->revision=uidDocumentRevision(doc);
    const char *keys[]={"data.selectedNode","data.selectedEdge"};
    char **values[]={&view->selected_node,&view->selected_edge};
    int initialList=0;
    int result=uidGraphReadAll(doc,node,view->rows);
    if (!result && itemId) {
        view->index=item_index(view,part,itemId,itemOwner);
        if (view->index<0 && part==UID_GRAPH_TYPE_PORTS && itemOwner) {
            /* A shorthand port is authored in its type's input or output list. */
            view->part=UID_GRAPH_TYPES;
            view->index=item_index(view,view->part,itemOwner,NULL);
            initialList=select_shorthand_port(view,itemId);
        }
    }
    for (int i=0;!result && i<2;++i) {
        uid_value selection;
        result=uidGetProperty(doc,node,keys[i],&selection);
        if (!result && !(*values[i]=strdup(selection.text))) result=UID_ERROR;
    }
    if (!result) result=build(view,focus,initialList);
    if (result) xideFormGraphViewDestroy(view);
    else {
        *owner=view;
        if (itemId && view->index>=0) (void)xuiListViewEnsureVisible(view->list,view->index);
    }
    return result;
}

int xideFormGraphViewIsOpen(const xide_form_graph_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormGraphViewDestroy(xide_form_graph_view *view)
{
    if (!view) return;
    const xui_widget widgets[]={view->preview,view->list,view->detail,view->kind,view->collection,view->note,view->add,view->remove,
        view->add_item,view->remove_item,view->move_item_up,view->move_item_down,view->apply,view->cancel};
    for (size_t i=0;i<sizeof(widgets)/sizeof(*widgets);++i)
        if (widgets[i] && !xuiWidgetGetParent(widgets[i])) xuiWidgetDestroy(widgets[i]);
    if (view->window) xideDialogDestroy(view->window);
    for (int i=0;i<UID_GRAPH_PART_COUNT;++i) xrtValueRelease(view->rows[i]);
    free(view->selected_node);
    free(view->selected_edge);
    free(view);
}
#undef TRY
