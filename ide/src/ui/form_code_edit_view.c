#include "ui/form_code_edit_view.h"
#include "designer/uid/uid_input_fields.h"
#include "designer/uid/uid_common.h"
#include "ui/dialog.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FIND_PICK, FIND_WHOLE, FIND_ORIGIN, FIND_RANGE, FIND_TAIL, FIND_ACTIONS };

struct xide_form_code_edit_view {
    uid_document *model;
    uid_id node;
    uint64_t identity,revision;
    int part,index,syncing;
    int pickingFind,findStart,findRangeStart,findRangeEnd;
    uid_code_rows rows;
    char *initialRows;
    xui_widget window,preview,list,fields,status;
    xui_widget add,remove,up,down,capture,find,cancel,apply;
    xui_widget findActions[FIND_ACTIONS];
};

static void status(xide_form_code_edit_view *view,const char *message)
{
    (void)xuiLabelSetText(view->status,message);
    xgeRenderRequest();
}

static int finish_fields(xide_form_code_edit_view *view)
{
    return !view->fields || !xuiPropertyGridIsEditing(view->fields) ||
        xuiPropertyGridEndEdit(view->fields,1)>0;
}

static int add_field(xui_widget grid,int group,const char *id,const char *label,const char *value,int type)
{
    const xui_property_desc_t item={.sId=id,.sName=label,.sValue=value,.sDefaultValue=value,.iType=type};
    int property=xuiPropertyGridAddProperty(grid,group,&item);
    if (property>=0 && type==XUI_TABLE_CELL_TYPE_COLOR && uidCommonConfigureRgba(grid,property)!=XUI_OK)
        return UID_ERROR;
    return property;
}

static int enum_field(xui_widget grid,int group,const char *id,const char *label,int value,
                      const uid_code_option *options,int count)
{
    char text[24];
    snprintf(text,sizeof(text),"%d",value);
    xui_combobox_item_t items[XUI_PROPERTY_GRID_OPTION_CAPACITY];
    int known=0;
    for (int i=0;i<count;++i) {
        items[i]=(xui_combobox_item_t){.sText=options[i].label,.iValue=options[i].value,.bEnabled=1};
        known|=value==options[i].value;
    }
    if (!known) items[count++]=(xui_combobox_item_t){.sText=text,.iValue=value,.bEnabled=1};
    int property=add_field(grid,group,id,label,text,XUI_TABLE_CELL_TYPE_ENUM);
    if (property<0) return property;
    const xui_table_grid_editor_config_t config={.iPrecision=-1,.bEnumUseValue=1,
        .iEnumSelectedValue=value,.arrEnumItemData=items,.iEnumItemCount=count};
    return xuiPropertyGridSetEditorConfig(grid,property,&config);
}

static int accepts_numeric_id(const uid_code_field *field)
{
    if (field->kind!=UID_CODE_ENUM) return 0;
    for (int i=0;i<field->option_count;++i)
        if (field->max<=field->options[i].value) return 0;
    return 1;
}

static int row_fields(xide_form_code_edit_view *view)
{
    xui_widget grid=view->fields;
    int result=xuiPropertyGridClear(grid);
    if (result || view->index<0) return result;
    const uid_code_part_desc *desc=&uidCodeParts[view->part];
    const uid_code_row *row=&view->rows.items[view->index];
    int group=xuiPropertyGridAddCategory(grid,"record",desc->label,1);
    if (group<0) return group;
    for (int i=0;i<desc->count;++i) {
        const uid_code_field *field=&desc->fields[i];
        const uid_code_cell *cell=&row->cells[i];
        char value[40];
        if (field->kind==UID_CODE_ENUM) {
            result=enum_field(grid,group,field->key,field->label,(int)cell->number,field->options,field->option_count);
            if (result) return result;
            continue;
        }
        if (field->kind==UID_CODE_FLAGS) {
            uint32_t flags=(uint32_t)cell->number;
            for (int j=0;j<field->option_count;++j) {
                const uid_code_option *option=&field->options[j];
                if (add_field(grid,group,option->key,option->label,
                    flags&(uint32_t)option->value ? "true" : "false",XUI_TABLE_CELL_TYPE_BOOL)<0) return UID_ERROR;
            }
            continue;
        }
        int type=XUI_TABLE_CELL_TYPE_TEXT;
        const char *text=value;
        if (field->kind==UID_CODE_STRING) text=cell->text ? cell->text : "";
        else if (field->kind==UID_CODE_BOOL) {
            type=XUI_TABLE_CELL_TYPE_BOOL;
            text=cell->number ? "true" : "false";
        } else if (field->kind==UID_CODE_COLOR) {
            type=XUI_TABLE_CELL_TYPE_COLOR;
            snprintf(value,sizeof(value),"#%08X",(uint32_t)cell->number);
        } else if (field->kind==UID_CODE_INT) {
            snprintf(value,sizeof(value),"%.0f",cell->number);
            type=uidCommonIntegerEditor(field->min,field->max);
        } else if (field->kind==UID_CODE_FLOAT) {
            snprintf(value,sizeof(value),"%.9g",cell->number);
            type=XUI_TABLE_CELL_TYPE_FLOAT;
        }
        if (add_field(grid,group,field->key,field->label,text,type)<0) return UID_ERROR;
    }
    int advanced=-1;
    for (int i=0;i<desc->count;++i) {
        const uid_code_field *field=&desc->fields[i];
        if (!accepts_numeric_id(field)) continue;
        if (advanced<0) advanced=xuiPropertyGridAddCategory(grid,"nativeIds","按编号指定",0);
        if (advanced<0) return advanced;
        char key[40],value[24],label[56];
        snprintf(key,sizeof(key),"native.%s",field->key);
        snprintf(value,sizeof(value),"%.0f",row->cells[i].number);
        snprintf(label,sizeof(label),"%s编号",field->label);
        if (add_field(grid,advanced,key,label,value,uidCommonIntegerEditor(field->min,field->max))<0)
            return UID_ERROR;
    }
    return XUI_OK;
}

static const uid_code_option find_modes[]={{"none","无",0},{"next","下一处",1},{"previous","上一处",2},{"all","全部匹配",3}};
static const uid_code_option find_windows[]={{"none","关闭",0},{"find","查找窗口",1},{"replace","替换窗口",2}};

static int find_fields(xide_form_code_edit_view *view,uid_code_settings settings)
{
    xui_widget grid=view->fields;
    int group=xuiPropertyGridAddCategory(grid,"query","查找",1);
    if (group<0) return group;
    if (add_field(grid,group,"find.pattern","查找文字",settings.find.sPattern,XUI_TABLE_CELL_TYPE_TEXT)<0 ||
        add_field(grid,group,"find.replacement","替换文字",settings.find.sReplacement,XUI_TABLE_CELL_TYPE_TEXT)<0) return UID_ERROR;
    int result=enum_field(grid,group,"find.previewMode","显示匹配",settings.find_mode,find_modes,4);
    if (!result) result=enum_field(grid,group,"behavior.findWindow","查找窗口",settings.find_window,find_windows,3);
    if (result) return result;
#define FLAG(KEY,LABEL,MASK,DEFAULT) if (add_field(grid,group,KEY,LABEL,settings.find.iFlags&MASK ? "true" : "false",XUI_TABLE_CELL_TYPE_BOOL)<0) return UID_ERROR;
    UID_TEXT_FIND_FLAGS(FLAG)
#undef FLAG
    view->findStart=settings.find.iStartOffset;
    view->findRangeStart=settings.find.iRangeStart;
    view->findRangeEnd=settings.find.iRangeEnd;
    return UID_OK;
}

static const char *field_text(xui_widget grid,const char *key)
{
    int index=xuiPropertyGridFindProperty(grid,key);
    const char *text=index>=0 ? xuiPropertyGridGetValue(grid,index) : NULL;
    return text ? text : "";
}

static uid_code_settings find_settings(xide_form_code_edit_view *view)
{
    uid_code_settings settings={.find={.iSize=sizeof(xui_find_options_t)}};
    xui_widget grid=view->fields;
    settings.find.sPattern=field_text(grid,"find.pattern");
    settings.find.sReplacement=field_text(grid,"find.replacement");
    settings.find_mode=atoi(field_text(grid,"find.previewMode"));
    settings.find_window=atoi(field_text(grid,"behavior.findWindow"));
#define FLAG(KEY,LABEL,MASK,DEFAULT) if (!strcmp(field_text(grid,KEY),"true")) settings.find.iFlags|=MASK;
    UID_TEXT_FIND_FLAGS(FLAG)
#undef FLAG
    settings.find.iStartOffset=view->findStart;
    settings.find.iRangeStart=view->findRangeStart;
    settings.find.iRangeEnd=view->findRangeEnd;
    return settings;
}

static int restore_find_selection(xide_form_code_edit_view *view)
{
    uid_code_rows rows={0};
    uid_code_settings original=uidCodeSettings(view->model,view->node,1);
    int result=uidCodeReadPart(view->model,view->node,UID_CODE_SELECTIONS,&rows);
    if (!result) result=uidCodeApplyRows(view->preview,UID_CODE_SELECTIONS,&rows,&original,1);
    uidCodeRowsClear(&rows,UID_CODE_SELECTIONS);
    return result;
}

static void update_find(xide_form_code_edit_view *view,int open)
{
    if (view->pickingFind) return;
    uid_code_settings settings=find_settings(view);
    if (open && !settings.find_window) settings.find_window=1;
    int explicitRange=view->findRangeEnd>view->findRangeStart || (view->findRangeStart>0 && !view->findRangeEnd);
    int result=UID_OK;
    if (!explicitRange && (settings.find.iFlags&XUI_FIND_SELECTION)) result=restore_find_selection(view);
    if (!result) result=uidCodeApplyFind(view->preview,&settings,open);
    if (result) { status(view,"请检查查找表达式与范围。"); return; }
    const char *scope=explicitRange ? (view->findRangeEnd ? "指定范围" : "指定位置到文末") :
        (settings.find.iFlags&XUI_FIND_SELECTION) ? "初始选区" : "代码全文";
    char message[128];
    if (*settings.find.sPattern && (settings.find_mode || open))
        snprintf(message,sizeof(message),"%s · %d 处匹配",scope,xuiCodeEditGetFindResultCount(view->preview));
    else snprintf(message,sizeof(message),"%s",scope);
    status(view,message);
}

static void set_find_picking(xide_form_code_edit_view *view,int picking)
{
    view->pickingFind=picking;
    (void)xuiButtonSetText(view->findActions[FIND_PICK],picking ? "返回查找结果" : "选择查找位置…");
    for (int i=FIND_ORIGIN;i<FIND_ACTIONS;++i) (void)xuiWidgetSetEnabled(view->findActions[i],picking);
    (void)xuiWidgetSetEnabled(view->find,!picking);
    (void)xuiWidgetSetEnabled(view->apply,!picking);
    if (!picking) return;
    xui_widget window=xuiCodeEditGetFindWindow(view->preview);
    if (window) (void)xuiWindowSetOpen(window,0);
    (void)xuiCodeEditClearFind(view->preview);
    (void)xuiSetFocusWidget(xuiWidgetGetContext(view->preview),view->preview);
    xui_code_document doc=xuiCodeEditGetDocument(view->preview);
    xui_code_selection_model selection=xuiCodeEditGetSelection(view->preview);
    if (view->findRangeStart || view->findRangeEnd) {
        int end=view->findRangeEnd ? view->findRangeEnd : xuiCodeDocumentGetLength(doc);
        (void)xuiCodeSelectionSetRange(selection,doc,view->findRangeStart,end);
    } else if (!strcmp(field_text(view->fields,"find.selection"),"true")) {
        (void)restore_find_selection(view);
    } else {
        (void)xuiCodeSelectionSetRange(selection,doc,view->findStart,view->findStart);
    }
    status(view,"拖选一段代码作为查找范围，或单击设置查找位置。");
}

static void set_find_scope_flag(xide_form_code_edit_view *view,int enabled)
{
    int row=xuiPropertyGridFindProperty(view->fields,"find.selection");
    view->syncing=1;
    (void)xuiPropertyGridSetValue(view->fields,row,enabled ? "true" : "false");
    view->syncing=0;
}

static void find_action(xui_widget widget,void *user)
{
    xide_form_code_edit_view *view=user;
    if (!finish_fields(view)) return;
    if (widget==view->findActions[FIND_PICK]) {
        set_find_picking(view,!view->pickingFind);
    } else if (widget==view->findActions[FIND_WHOLE]) {
        view->findRangeStart=view->findRangeEnd=0;
        set_find_scope_flag(view,0);
        set_find_picking(view,0);
    } else if (view->pickingFind) {
        int start,end;
        if (xuiCodeSelectionGetRange(xuiCodeEditGetSelection(view->preview),&start,&end)!=XUI_OK) return;
        if (widget==view->findActions[FIND_ORIGIN]) view->findStart=start;
        else {
            if (widget==view->findActions[FIND_RANGE] && start==end) {
                status(view,"请先在代码中选中文字。");
                return;
            }
            view->findRangeStart=start;
            view->findRangeEnd=widget==view->findActions[FIND_TAIL] ? 0 : end;
            set_find_scope_flag(view,view->findRangeStart || view->findRangeEnd);
        }
        set_find_picking(view,0);
    }
    update_find(view,0);
}

static int preview_rows(xide_form_code_edit_view *view)
{
    uid_code_settings settings=uidCodeSettings(view->model,view->node,1);
    if (view->part==UID_CODE_STYLES) {
        xui_code_style_t styles[XUI_CODE_STYLE_COUNT];
        uidCodeBaseStyles(view->model,view->node,styles);
        int result=xuiCodeThemeSetDefault(xuiCodeEditGetTheme(view->preview));
        for (int i=0;!result && i<XUI_CODE_STYLE_COUNT;++i) result=xuiCodeEditSetStyle(view->preview,i,&styles[i]);
        if (result) return result;
    }
    return uidCodeApplyRows(view->preview,view->part,&view->rows,&settings,1);
}

static void row_label(const xide_form_code_edit_view *view,int index,char *text,size_t capacity)
{
    const uid_code_part_desc *desc=&uidCodeParts[view->part];
    const uid_code_cell *cell=&view->rows.items[index].cells[0];
    const uid_code_field *field=&desc->fields[0];
    for (int i=0;i<field->option_count;++i)
        if (field->options[i].value==(int)cell->number) {
            snprintf(text,capacity,"%d  %s",index+1,field->options[i].label);
            return;
        }
    snprintf(text,capacity,"%d  %s %.0f",index+1,field->label,cell->number);
}

static int refresh(xide_form_code_edit_view *view)
{
    view->syncing=1;
    char labels[UID_CODE_ROW_LIMIT][112];
    const char *items[UID_CODE_ROW_LIMIT];
    for (int i=0;i<view->rows.count;++i) {
        row_label(view,i,labels[i],sizeof(labels[i]));
        items[i]=labels[i];
    }
    int result=xuiListViewSetItems(view->list,items,view->rows.count);
    if (!result) result=xuiListViewSetSelected(view->list,view->index);
    if (!result && view->index>=0) result=xuiListViewEnsureVisible(view->list,view->index);
    if (!result) result=row_fields(view);
    (void)xuiWidgetSetEnabled(view->add,view->rows.count<UID_CODE_ROW_LIMIT);
    (void)xuiWidgetSetEnabled(view->remove,view->index>=0);
    (void)xuiWidgetSetEnabled(view->up,view->index>0);
    (void)xuiWidgetSetEnabled(view->down,view->index>=0 && view->index+1<view->rows.count);
    if (view->capture) (void)xuiWidgetSetEnabled(view->capture,view->index>=0);
    view->syncing=0;
    if (!result) result=preview_rows(view);
    status(view,result ? "请检查条目是否有效，以及编号是否重复。" : "");
    return result;
}

static void select_row(xui_widget list,int index,void *user)
{
    xide_form_code_edit_view *view=user;
    if (view->syncing || index<0 || index>=view->rows.count || view->index==index) return;
    if (!finish_fields(view)) {
        view->syncing=1;
        (void)xuiListViewSetSelected(list,view->index);
        view->syncing=0;
        return;
    }
    view->index=index;
    (void)refresh(view);
}

static int validate_field(xui_widget grid,int index,const char *key,const char *text,int type,void *user)
{
    (void)grid; (void)index; (void)type;
    xide_form_code_edit_view *view=user;
    if (view->syncing || view->part==UID_CODE_FIND || view->index<0) return 1;
    const uid_code_part_desc *desc=&uidCodeParts[view->part];
    int numeric_id=!strncmp(key,"native.",7);
    if (numeric_id) key+=7;
    for (int i=0;i<desc->count;++i) {
        const uid_code_field *field=&desc->fields[i];
        if (strcmp(key,field->key)) continue;
        if (field->kind==UID_CODE_COLOR) return uidCommonParseColor(text,NULL);
        if (field->kind==UID_CODE_INT || (numeric_id && accepts_numeric_id(field)))
            return uidCommonParseInteger(text,(int64_t)field->min,(int64_t)field->max,NULL);
        break;
    }
    return 1;
}

static void change_field(xui_widget grid,int index,const char *key,const char *text,int type,void *user)
{
    (void)index;
    (void)type;
    xide_form_code_edit_view *view=user;
    if (view->syncing) return;
    if (view->part==UID_CODE_FIND) {
        update_find(view,0);
        return;
    }
    if (view->index<0) return;
    const uid_code_part_desc *desc=&uidCodeParts[view->part];
    uid_code_row *row=&view->rows.items[view->index];
    int numeric_id=!strncmp(key,"native.",7);
    if (numeric_id) key+=7;
    for (int i=0;i<desc->count;++i) {
        const uid_code_field *field=&desc->fields[i];
        uid_code_cell *cell=&row->cells[i];
        if (!strcmp(key,field->key) && (!numeric_id || accepts_numeric_id(field))) {
            uid_code_cell parsed={.number=cell->number};
            int result=uidCodeFieldFromLegacy(field,text,&parsed);
            if (!result) { free(cell->text); *cell=parsed; }
            if (result) { status(view,"无法保存这个字段。"); return; }
            if (accepts_numeric_id(field)) {
                char alternate[40],value[24];
                snprintf(alternate,sizeof(alternate),"%s%s",numeric_id ? "" : "native.",field->key);
                snprintf(value,sizeof(value),"%.0f",cell->number);
                int target=xuiPropertyGridFindProperty(grid,alternate);
                if (target>=0) (void)xuiPropertyGridSetValue(grid,target,value);
            }
            break;
        }
        if (field->kind==UID_CODE_FLAGS) {
            for (int j=0;j<field->option_count;++j) {
                const uid_code_option *option=&field->options[j];
                if (strcmp(key,option->key)) continue;
                uint32_t mask=(uint32_t)option->value,flags=(uint32_t)cell->number;
                cell->number=!strcmp(text,"true") ? flags|mask : flags&~mask;
                break;
            }
        }
    }
    int result=preview_rows(view);
    status(view,result ? "请检查条目是否有效，以及编号是否重复。" : "");
}

static void row_action(xui_widget widget,void *user)
{
    xide_form_code_edit_view *view=user;
    if (!finish_fields(view)) return;
    if (widget==view->add) {
        if (uidCodeRowsAppend(&view->rows,view->part)) { status(view,"无法添加条目。"); return; }
        view->index=view->rows.count-1;
        if (view->part==UID_CODE_MARGINS || view->part==UID_CODE_INDICATORS) {
            int id=1;
            for (int i=0;i<view->index;++i) {
                double used=view->rows.items[i].cells[0].number;
                if (used>=id && used<INT32_MAX) id=(int)used+1;
            }
            view->rows.items[view->index].cells[0].number=id;
        }
    } else if (view->index>=0 && widget==view->remove) {
        uidCodeRowsRemove(&view->rows,view->part,view->index);
        if (view->index>=view->rows.count) view->index=view->rows.count-1;
    } else if (view->index>=0) {
        int next=view->index+(widget==view->up ? -1 : 1);
        if (next<0 || next>=view->rows.count) return;
        uid_code_row temporary=view->rows.items[next];
        view->rows.items[next]=view->rows.items[view->index];
        view->rows.items[view->index]=temporary;
        view->index=next;
    }
    (void)refresh(view);
}

static void capture_range(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_code_edit_view *view=user;
    int anchor,caret;
    if (view->index<0 || !finish_fields(view) ||
        xuiCodeSelectionGetRange(xuiCodeEditGetSelection(view->preview),&anchor,&caret)) return;
    uid_code_cell *cell=view->rows.items[view->index].cells;
    if (view->part==UID_CODE_SELECTIONS) {
        cell[0].number=anchor;
        cell[1].number=caret;
    } else {
        if (anchor==caret) { status(view,"请先在代码预览中选中文字。"); return; }
        int start=view->part==UID_CODE_DIAGNOSTICS ? 1 : 2;
        cell[start].number=anchor<caret ? anchor : caret;
        cell[start+1].number=anchor>caret ? anchor : caret;
    }
    (void)refresh(view);
}

static void show_find(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_code_edit_view *view=user;
    if (!finish_fields(view)) return;
    update_find(view,1);
}

static void cancel(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_code_edit_view *view=user;
    xui_widget find=xuiCodeEditGetFindWindow(view->preview);
    if (find) (void)xuiWindowSetOpen(find,0);
    (void)xideDialogSetOpen(view->window,0);
}

static int store_find(xide_form_code_edit_view *view)
{
    uid_code_settings settings=find_settings(view);
    const uid_id id=view->node;
    const uid_change changes[]={
        {id,"find.pattern",uidString(settings.find.sPattern)},
        {id,"find.replacement",uidString(settings.find.sReplacement)},
        {id,"find.previewMode",uidNumber(settings.find_mode)},
        {id,"behavior.findWindow",uidNumber(settings.find_window)},
        {id,"find.startOffset",uidNumber(settings.find.iStartOffset)},
        {id,"find.rangeStart",uidNumber(settings.find.iRangeStart)},
        {id,"find.rangeEnd",uidNumber(settings.find.iRangeEnd)},
#define FLAG(KEY,LABEL,MASK,DEFAULT) {id,KEY,uidBool((settings.find.iFlags&MASK)!=0)},
        UID_TEXT_FIND_FLAGS(FLAG)
#undef FLAG
    };
    return uidSetProperties(view->model,changes,(int)(sizeof(changes)/sizeof(*changes)));
}

static void apply(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_code_edit_view *view=user;
    if (!uidAcceptResult(view->model,view->identity,view->revision)) {
        status(view,"窗体已更新，请重新打开属性编辑器。");
        return;
    }
    if (!finish_fields(view)) return;
    int result;
    if (view->part==UID_CODE_TEXT) {
        const char *text=xuiCodeEditGetText(view->preview);
        if (strlen(text)>UID_MAX_TEXT) { status(view,"代码超过窗体属性的长度上限。"); return; }
        result=uidSetProperty(view->model,view->node,"data.text",uidString(text));
    } else if (view->part==UID_CODE_FIND) {
        result=store_find(view);
    } else {
        char *json=NULL;
        result=preview_rows(view);
        if (!result) result=uidCodeRowsWrite(&view->rows,view->part,&json);
        if (!result && strcmp(json,view->initialRows))
            result=uidSetProperty(view->model,view->node,uidCodeParts[view->part].key,uidArray(json));
        uidFree(json);
    }
    if (result) status(view,"无法保存，请检查当前设置。");
    else cancel(NULL,view);
}

#define TRY(CALL) do { int result_=(CALL); if (result_) return result_; } while (0)
static int button(xide_app *app,xui_widget *out,const char *label,xui_widget_action_proc action,void *user)
{
    const xui_button_desc_t desc={.iSize=sizeof(desc),.pFont=app->uiFont,.sText=label};
    TRY(xuiButtonCreate(app->context,out,&desc));
    return xuiButtonSetClick(*out,action,user);
}

static int build(xide_form_code_edit_view *view,xide_app *app)
{
    int part=view->part;
    TRY(xideDialogCreate(app,&view->window,uidCodeParts[part].label,1000,740,14));
    TRY(xideDialogSetCancel(view->window,cancel,view));
    TRY(xideDialogFormBegin(view->window,944,655));
    TRY(uidCodeCreate(app->context,app->uiFont,view->model,view->node,1,0,&view->preview));
    TRY(xuiWidgetSetAccessibleName(view->preview,part==UID_CODE_TEXT ? "代码内容" : "代码原生预览"));
    TRY(xuiCodeEditSetReadonly(view->preview,part!=UID_CODE_TEXT));
    if (part>=UID_CODE_MARKERS) {
        const xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=app->uiFont};
        TRY(xuiListViewCreate(app->context,&view->list,&list));
        TRY(xuiListViewSetSelect(view->list,select_row,view));
        const xui_widget panes[]={view->list,view->preview};
        TRY(xideDialogFormRow(view->window,panes,2,255,1));
        TRY(button(app,&view->add,"添加",row_action,view));
        TRY(button(app,&view->remove,"删除",row_action,view));
        TRY(button(app,&view->up,"上移",row_action,view));
        TRY(button(app,&view->down,"下移",row_action,view));
        const xui_widget actions[]={view->add,view->remove,view->up,view->down};
        TRY(xideDialogFormRow(view->window,actions,4,30,0));
        if (part==UID_CODE_DIAGNOSTICS || part==UID_CODE_INDICATORS || part==UID_CODE_SELECTIONS) {
            TRY(button(app,&view->capture,"使用预览选区",capture_range,view));
            TRY(xideDialogFormBlock(view->window,view->capture,30,0));
        }
    } else {
        TRY(xideDialogFormBlock(view->window,view->preview,part==UID_CODE_TEXT ? 563 : 205,1));
    }
    if (part==UID_CODE_FIND) {
        const char *labels[]={"选择查找位置…","查找全文","从此处查找","使用所选范围","从此处到文末"};
        for (int i=0;i<FIND_ACTIONS;++i) TRY(button(app,&view->findActions[i],labels[i],find_action,view));
        TRY(xideDialogFormRow(view->window,view->findActions+FIND_PICK,2,30,0));
        TRY(xideDialogFormRow(view->window,view->findActions+FIND_ORIGIN,3,30,0));
    }
    if (part!=UID_CODE_TEXT) {
        const xui_property_grid_desc_t desc={.iSize=sizeof(desc),.pFont=app->uiFont};
        TRY(xuiPropertyGridCreate(app->context,&view->fields,&desc));
        TRY(xuiPropertyGridSetEditMode(view->fields,XUI_TABLE_GRID_EDIT_QUICK));
        xuiPropertyGridSetValidate(view->fields,validate_field,view);
        TRY(xuiPropertyGridSetChange(view->fields,change_field,view));
        TRY(xideDialogFormBlock(view->window,view->fields,part==UID_CODE_FIND ? 272 : 255,1));
    }
    if (part==UID_CODE_FIND) {
        TRY(find_fields(view,uidCodeSettings(view->model,view->node,1)));
        TRY(button(app,&view->find,"预览查找窗口",show_find,view));
        TRY(xideDialogFormBlock(view->window,view->find,30,0));
    }
    const xui_label_desc_t note={.iSize=sizeof(note),.pFont=app->uiFont};
    TRY(xuiLabelCreate(app->context,&view->status,&note));
    TRY(xideDialogFormBlock(view->window,view->status,22,0));
    TRY(button(app,&view->cancel,"取消",cancel,view));
    TRY(button(app,&view->apply,"应用",apply,view));
    const xui_widget buttons[]={view->cancel,view->apply};
    TRY(xideDialogFormActions(view->window,buttons,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

int xideFormCodeEditViewOpen(xide_form_code_edit_view **owner,xide_app *app,uid_document *model,
                            uid_id node,int part,xui_widget focus)
{
    if (xideFormCodeEditViewIsOpen(*owner)) return UID_BUSY;
    xideFormCodeEditViewDestroy(*owner);
    *owner=NULL;
    xide_form_code_edit_view *view=calloc(1,sizeof(*view));
    if (!view) return UID_ERROR;
    view->model=model;
    view->node=node;
    view->part=part;
    view->identity=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    int result=part>=UID_CODE_MARKERS ? uidCodeReadPart(model,node,part,&view->rows) : UID_OK;
    if (!result && part>=UID_CODE_MARKERS) result=uidCodeRowsWrite(&view->rows,part,&view->initialRows);
    view->index=view->rows.count ? 0 : -1;
    if (!result) result=build(view,app);
    if (!result && part>=UID_CODE_MARKERS) (void)refresh(view);
    if (!result && part==UID_CODE_FIND) { set_find_picking(view,0); update_find(view,0); }
    if (!result) result=xideDialogSetFocusRestore(view->window,focus);
    if (!result) result=xideDialogSetOpen(view->window,1);
    if (result) xideFormCodeEditViewDestroy(view);
    else *owner=view;
    return result;
}

int xideFormCodeEditViewIsOpen(const xide_form_code_edit_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormCodeEditViewDestroy(xide_form_code_edit_view *view)
{
    if (!view) return;
    const xui_widget widgets[]={view->preview,view->list,view->fields,view->status,view->add,view->remove,
        view->up,view->down,view->capture,view->find,view->cancel,view->apply};
    for (size_t i=0;i<sizeof(widgets)/sizeof(*widgets);++i)
        if (widgets[i] && !xuiWidgetGetParent(widgets[i])) (void)xuiWidgetDestroy(widgets[i]);
    for (int i=0;i<FIND_ACTIONS;++i)
        if (view->findActions[i] && !xuiWidgetGetParent(view->findActions[i])) (void)xuiWidgetDestroy(view->findActions[i]);
    xideDialogDestroy(view->window);
    uidCodeRowsClear(&view->rows,view->part);
    uidFree(view->initialRows);
    free(view);
}
