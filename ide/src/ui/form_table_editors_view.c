#include "ui/form_table_editors_view.h"
#include "designer/uid/uid_common.h"
#include "designer/uid/uid_table_edit_xui.h"
#include "designer/uid/uid_table_fields.h"
#include "ui/dialog.h"
#include "ui/form_file_formats.h"
#include "ui/form_text_view.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { RULE_FIELDS, CHOICES, PALETTE };
enum { ADD, REMOVE, UP, DOWN, OPTIONS, COLORS, EDIT_TEXT, RESET, CANCEL, APPLY, BUTTONS };
enum { GENERAL, NUMERIC, ENUMERATION, COLOR, DATE, ACTION };
enum { ROW, COLUMN, TYPE, NULLABLE, MINIMUM, MAXIMUM, STEP, PRECISION,
       SELECTED, USE_VALUE, SELECTED_VALUE, ALPHA, DATE_MODE, SHOW_SECONDS, DATE_FORMAT,
       DATE_MINIMUM, DATE_MAXIMUM, RANGE_SPAN, RANGE_SEPARATOR, ACTION_TEXT, FILE_FILTER, FIELDS };

typedef struct editor_field {
    const char* label;
    int group, type;
    size_t offset;
    unsigned flag;
} editor_field;

#define FIELD(LABEL, GROUP, TYPE, MEMBER, FLAG) {LABEL,GROUP,XUI_TABLE_CELL_TYPE_##TYPE,offsetof(uid_table_editor_rule,MEMBER),FLAG}
static const editor_field ruleFields[FIELDS]={
    [ROW]=FIELD("行",GENERAL,ENUM,row,0),
    [COLUMN]=FIELD("列",GENERAL,ENUM,column,0),
    [TYPE]=FIELD("匹配类型",GENERAL,ENUM,type,0),
    [NULLABLE]=FIELD("允许空值",GENERAL,ENUM,numbers.nullable,UID_EDIT_NULLABLE),
    [MINIMUM]=FIELD("最小值",NUMERIC,FLOAT,numbers.minimum,UID_EDIT_MIN),
    [MAXIMUM]=FIELD("最大值",NUMERIC,FLOAT,numbers.maximum,UID_EDIT_MAX),
    [STEP]=FIELD("步长",NUMERIC,FLOAT,numbers.step,UID_EDIT_STEP),
    [PRECISION]=FIELD("小数位数",NUMERIC,INT,numbers.precision,UID_EDIT_PRECISION),
    [SELECTED]=FIELD("默认选项序号",ENUMERATION,INT,selected,UID_EDIT_SELECTED),
    [USE_VALUE]=FIELD("使用选项值",ENUMERATION,ENUM,use_value,UID_EDIT_USE_VALUE),
    [SELECTED_VALUE]=FIELD("默认选项值",ENUMERATION,INT,selected_value,UID_EDIT_SELECTED_VALUE),
    [ALPHA]=FIELD("允许透明度",COLOR,ENUM,alpha,UID_EDIT_ALPHA),
    [DATE_MODE]=FIELD("日期模式",DATE,ENUM,date_mode,UID_EDIT_DATE_MODE),
    [SHOW_SECONDS]=FIELD("显示秒",DATE,ENUM,seconds,UID_EDIT_SECONDS),
    [DATE_FORMAT]=FIELD("显示格式",DATE,TEXT,format,0),
    [DATE_MINIMUM]=FIELD("最早时间",DATE,DATETIME,date_minimum,UID_EDIT_DATE_MIN),
    [DATE_MAXIMUM]=FIELD("最晚时间",DATE,DATETIME,date_maximum,UID_EDIT_DATE_MAX),
    [RANGE_SPAN]=FIELD("默认范围（秒）",DATE,FLOAT,span,UID_EDIT_SPAN),
    [RANGE_SEPARATOR]=FIELD("范围连接文字",DATE,TEXT,separator,0),
    [ACTION_TEXT]=FIELD("操作按钮文字",ACTION,TEXT,action,0),
    [FILE_FILTER]=FIELD("文件筛选",ACTION,TEXT,filter,0),
};
#undef FIELD

static const char* const typeNames[]={"任意类型",
#define EDIT_TYPE(ID, CONSTANT, LABEL, LEGACY) [1+ID]=LABEL,
    UID_TABLE_COLUMN_TYPES(EDIT_TYPE)
#undef EDIT_TYPE
};
static const char* const dateNames[]={"使用默认模式","日期","时间","日期和时间","日期范围","时间范围","日期和时间范围"};
static const char* const booleanNames[]={"使用默认值","开启","关闭"};

enum { FILTER_ADD, FILTER_REMOVE, FILTER_UP, FILTER_DOWN, FORMAT_ADD, FORMAT_REMOVE,
       FILTER_CANCEL, FILTER_APPLY, FILTER_BUTTONS };

typedef struct file_filter_group {
    char *name, **formats;
    int count;
} file_filter_group;

typedef struct file_filter_editor {
    file_filter_group* groups;
    char* initial;
    int count, group, format, rule, loading;
    xui_widget window, list, formats, name, pattern, preset, status, buttons[FILTER_BUTTONS];
} file_filter_editor;

struct xide_form_table_editors_view {
    xui_widget window, list, details, status, buttons[BUTTONS];
    xide_app *app;
    xide_form_text_view *textView;
    file_filter_editor filter;
    int textRule, textMode, textRow;
    uid_document* model;
    uid_id node;
    uint64_t modelId, revision;
    char* initialRules;
    uid_table_editor_rules rules;
    uid_table_columns columns;
    uid_table_rows rows;
    int cellRow, cellColumn, cellType;
    int selected, mode, fieldCount, fields[FIELDS],single;
    uid_grid_property *targetProperty;
    char propertyValue[XUI_PROPERTY_GRID_VALUE_CAPACITY],propertyDefault[XUI_PROPERTY_GRID_VALUE_CAPACITY];
    void (*applied)(void *);
    void *applyUser;
    const char* rowLabels[UID_MAX_TABLE_ROWS+1];
    const char* columnLabels[UID_MAX_TABLE_COLUMNS+1];
    char rowNames[UID_MAX_TABLE_ROWS][24];
    char tags[UID_MAX_TABLE_EDITORS][96];
    char values[FIELDS+UID_MAX_TABLE_EDITOR_ITEMS][48];
};

static uid_table_editor_rule* selectedRule(xide_form_table_editors_view* view)
{
    return view->selected>=0 && view->selected<view->rules.count ? &view->rules.items[view->selected] : NULL;
}

static void status(xide_form_table_editors_view* view, const char* text)
{
    (void)xuiLabelSetText(view->status,text);
    xgeRenderRequest();
}

static int editorGroup(int type)
{
    switch (type) {
    case UID_COLUMN_NUMBER: case UID_COLUMN_INTEGER: return NUMERIC;
    case UID_COLUMN_ENUM: return ENUMERATION;
    case UID_COLUMN_COLOR: return COLOR;
    case UID_COLUMN_DATE: case UID_COLUMN_TIME: case UID_COLUMN_DATETIME: return DATE;
    case UID_COLUMN_FILE: case UID_COLUMN_IMAGE: case UID_COLUMN_CUSTOM: case UID_COLUMN_PICKER: return ACTION;
    default: return GENERAL;
    }
}

static int isNumberField(int id)
{
    return id>=NULLABLE && id<=PRECISION;
}

static unsigned* fieldFlags(uid_table_editor_rule* rule, int id)
{
    return isNumberField(id) ? &rule->numbers.present : &rule->present;
}

static int scopedIndex(const xide_form_table_editors_view* view, int id, int option)
{
    if (id==ROW) {
        for (int i=0; i<view->rows.count; ++i) if (view->rows.items[i].id==option) return i+1;
    } else {
        for (int i=0; i<view->columns.count; ++i) if (view->columns.items[i].id==option) return i+1;
    }
    return 0;
}

static int dateMode(const uid_table_editor_rule* rule)
{
    if (rule->present & UID_EDIT_DATE_MODE) return rule->date_mode;
    if (rule->type==UID_COLUMN_TIME) return XUI_DATE_PICKER_MODE_TIME;
    return rule->type==UID_COLUMN_DATE ? XUI_DATE_PICKER_MODE_DATE : XUI_DATE_PICKER_MODE_DATETIME;
}

static int fieldType(const uid_table_editor_rule* rule, int id)
{
    if (id!=DATE_MINIMUM && id!=DATE_MAXIMUM) return ruleFields[id].type;
    int mode=dateMode(rule);
    if (mode==XUI_DATE_PICKER_MODE_TIME || mode==XUI_DATE_PICKER_MODE_TIME_RANGE) return XUI_TABLE_CELL_TYPE_TIME;
    if (mode==XUI_DATE_PICKER_MODE_DATE || mode==XUI_DATE_PICKER_MODE_DATE_RANGE) return XUI_TABLE_CELL_TYPE_DATE;
    return XUI_TABLE_CELL_TYPE_DATETIME;
}

static int enumOptions(xide_form_table_editors_view* view, uid_table_editor_rule* rule, int id,
                       const char* const** choices, int* selected)
{
    switch (id) {
    case ROW: *choices=view->rowLabels; *selected=scopedIndex(view,id,rule->row); return view->rows.count+1;
    case COLUMN: *choices=view->columnLabels; *selected=scopedIndex(view,id,rule->column); return view->columns.count+1;
    case TYPE: *choices=typeNames; *selected=rule->type+1; return UID_COLUMN_TYPES+1;
    case DATE_MODE: *choices=dateNames; *selected=(rule->present & UID_EDIT_DATE_MODE) ? rule->date_mode+1 : 0; return 7;
    default: {
        const editor_field* field=&ruleFields[id];
        const int* value=(const int*)((const char*)rule+field->offset);
        *choices=booleanNames;
        *selected=(*fieldFlags(rule,id) & field->flag) ? *value ? 1 : 2 : 0;
        return 3;
    }
    }
}

static int detailsCount(xui_widget widget, void* user)
{
    (void)widget;
    xide_form_table_editors_view* view=user;
    uid_table_editor_rule* rule=selectedRule(view);
    if (!rule) return 0;
    return view->mode==CHOICES ? rule->choice_count : view->mode==PALETTE ? rule->palette_count : view->fieldCount;
}

static int needsFullText(const char *text)
{
    return text && (strlen(text)>=XUI_TABLE_GRID_VALUE_CAPACITY || strpbrk(text,"\r\n")!=NULL);
}

static int selectsByValue(const uid_table_editor_rule *rule)
{
    return (rule->present&UID_EDIT_USE_VALUE) && rule->use_value;
}

static int choiceForValue(const uid_table_editor_rule *rule,int value)
{
    for (int i=0;i<rule->choice_count;++i)
        if (rule->choices[i].enabled && rule->choices[i].value==value) return i;
    return -1;
}

static int canSetDefault(const uid_table_editor_rule *rule,int row)
{
    return rule->choices[row].enabled &&
        (!selectsByValue(rule) || choiceForValue(rule,rule->choices[row].value)==row);
}

static int isDefault(const uid_table_editor_rule *rule,int row)
{
    if (selectsByValue(rule))
        return (rule->present&UID_EDIT_SELECTED_VALUE) && choiceForValue(rule,rule->selected_value)==row;
    return (rule->present&UID_EDIT_SELECTED) && rule->selected==row && rule->choices[row].enabled;
}

static void setDefault(uid_table_editor_rule *rule,int row,int selected)
{
    int byValue=selectsByValue(rule);
    unsigned flag=byValue ? UID_EDIT_SELECTED_VALUE : UID_EDIT_SELECTED;
    if (!selected) {
        rule->present&=~flag;
        return;
    }
    if (byValue) rule->selected_value=rule->choices[row].value;
    else rule->selected=row;
    rule->present|=flag;
}

enum { PROPERTY_VALUE=1, PROPERTY_DEFAULT=2, EDITOR_DEFAULT=4 };

static int propertyMatchesChoice(const char *text,const uid_table_editor_choice *choice,int byValue)
{
    if (!byValue) return !strcmp(text,choice->text);
    int64_t value;
    return uidCommonParseInteger(text,INT_MIN,INT_MAX,&value) && value==choice->value;
}

static int linkedPropertyValues(const xide_form_table_editors_view *view,const uid_table_editor_rule *rule,
                                int row,int byValue)
{
    if (!view->targetProperty || selectsByValue(rule)!=byValue) return 0;
    const uid_table_editor_choice *choice=&rule->choices[row];
    /* Keep the stored key when another option still offers it. */
    for (int i=0;i<rule->choice_count;++i) {
        if (i==row) continue;
        const uid_table_editor_choice *other=&rule->choices[i];
        if (byValue ? other->value==choice->value : !strcmp(other->text,choice->text)) return 0;
    }
    int linked=0;
    if (propertyMatchesChoice(view->propertyValue,choice,byValue)) linked|=PROPERTY_VALUE;
    if (propertyMatchesChoice(view->propertyDefault,choice,byValue)) linked|=PROPERTY_DEFAULT;
    if (byValue && (rule->present&UID_EDIT_SELECTED_VALUE) && rule->selected_value==choice->value)
        linked|=EDITOR_DEFAULT;
    return linked;
}

static void updatePropertyValues(xide_form_table_editors_view *view,int linked,const char *text)
{
    if (linked&PROPERTY_VALUE) strcpy(view->propertyValue,text);
    if (linked&PROPERTY_DEFAULT) strcpy(view->propertyDefault,text);
}

static int detailsCell(xui_widget widget, int row, int column, xui_table_view_cell_t* cell, void* user)
{
    xide_form_table_editors_view* view=user;
    uid_table_editor_rule* rule=selectedRule(view);
    if (!rule || row<0 || row>=detailsCount(widget,user) || column<0) return 0;
    char* text=view->values[row];
    size_t capacity=sizeof(view->values[0]);
    *cell=(xui_table_view_cell_t){.sText=text,.iType=XUI_TABLE_CELL_TYPE_TEXT};
    if (view->mode==CHOICES) {
        const uid_table_editor_choice* choice=&rule->choices[row];
        if (column==0) {
            cell->sText=choice->text;
            if (needsFullText(cell->sText)) cell->iType=XUI_TABLE_CELL_TYPE_CUSTOM;
        }
        else if (column==1) { snprintf(text,capacity,"%d",choice->value); }
        else if (column==2) { cell->iType=XUI_TABLE_CELL_TYPE_BOOL; cell->sText=choice->enabled ? "true" : "false"; }
        else if (column==3) {
            cell->iType=XUI_TABLE_CELL_TYPE_BOOL;
            cell->sText=isDefault(rule,row) ? "true" : "false";
            cell->bReadOnly=!canSetDefault(rule,row);
        }
        else return 0;
        return 1;
    }
    if (view->mode==PALETTE) {
        cell->iType=XUI_TABLE_CELL_TYPE_COLOR;
        snprintf(text,capacity,"#%08X",rule->palette[row]);
        return column==0;
    }
    int id=view->fields[row];
    const editor_field* field=&ruleFields[id];
    if (!column) { cell->sText=field->label; cell->bReadOnly=1; return 1; }
    if (column!=1) return 0;
    if (id==FILE_FILTER) {
        cell->sText=rule->filter && *rule->filter ? "编辑筛选项…" : "使用默认筛选…";
        cell->iType=XUI_TABLE_CELL_TYPE_PICKER;
        return 1;
    }
    int type=fieldType(rule,id);
    cell->iType=id==SELECTED_VALUE ? XUI_TABLE_CELL_TYPE_TEXT : type;
    const void* value=(const char*)rule+field->offset;
    if (cell->iType==XUI_TABLE_CELL_TYPE_ENUM) {
        const char* const* choices;
        int selected;
        (void)enumOptions(view,rule,id,&choices,&selected);
        cell->sText=choices[selected];
        return 1;
    }
    *text=0;
    if (field->flag && !(*fieldFlags(rule,id) & field->flag)) return 1;
    switch (type) {
    case XUI_TABLE_CELL_TYPE_FLOAT:
        snprintf(text,capacity,"%.9g",id==RANGE_SPAN ? (double)rule->span/1000.0 : *(const double*)value);
        break;
    case XUI_TABLE_CELL_TYPE_INT:
        snprintf(text,capacity,"%d",id==SELECTED ? rule->selected+1 : *(const int*)value);
        break;
    case XUI_TABLE_CELL_TYPE_DATE: case XUI_TABLE_CELL_TYPE_TIME: case XUI_TABLE_CELL_TYPE_DATETIME:
        uidTableEditorFormatDate(*(const int64_t*)value,dateMode(rule),text,capacity);
        break;
    default:
        cell->sText=*(char* const*)value ? *(char* const*)value : "";
        if (needsFullText(cell->sText)) cell->iType=XUI_TABLE_CELL_TYPE_CUSTOM;
        break;
    }
    return 1;
}

static int ruleCount(xui_widget widget, void* user)
{
    (void)widget;
    return ((xide_form_table_editors_view*)user)->rules.count;
}

static int ruleCell(xui_widget widget, int row, int column, xui_table_view_cell_t* cell, void* user)
{
    xide_form_table_editors_view* view=user;
    if (row<0 || row>=ruleCount(widget,user) || column<0 || column>1) return 0;
    const uid_table_editor_rule* rule=&view->rules.items[row];
    const char* text=typeNames[1+rule->type];
    if (!column) {
        int r=scopedIndex(view,ROW,rule->row), c=scopedIndex(view,COLUMN,rule->column);
        char* title=view->tags[row];
        size_t size=sizeof(view->tags[0]);
        const char* rowLabel=rule->row && !r ? "原行已删除" : view->rowLabels[r];
        if (c) snprintf(title,size,"%s · 第 %d 列",rowLabel,c);
        else snprintf(title,size,"%s · %s",rowLabel,rule->column ? "原列已删除" : "全部列");
        text=title;
    }
    *cell=(xui_table_view_cell_t){.sText=text,.iType=XUI_TABLE_CELL_TYPE_TEXT,.bReadOnly=1};
    return 1;
}

static int optionIndex(const char* const* options, int count, const char* text)
{
    for (int i=0; i<count; ++i) if (!strcmp(text,options[i])) return i;
    return -1;
}

static int configureField(xui_widget widget, int row, int column, int type, xui_table_grid_editor_config_t* config, void* user)
{
    xide_form_table_editors_view* view=user;
    uid_table_editor_rule* rule=selectedRule(view);
    if (!rule || row<0 || row>=detailsCount(widget,user)) return 0;
    int id=view->mode==RULE_FIELDS ? view->fields[row] : -1;
    if (view->mode==RULE_FIELDS && column!=1) return 0;
    if (id==FILE_FILTER) return 0;
    if (type==XUI_TABLE_CELL_TYPE_ENUM) {
        const char* const* options;
        config->iEnumItemCount=enumOptions(view,rule,id,&options,&config->iEnumSelected);
        config->arrEnumItems=(const char**)options;
    } else if (type==XUI_TABLE_CELL_TYPE_FLOAT || type==XUI_TABLE_CELL_TYPE_INT) {
        config->fMin=-1000000000;
        config->fMax=1000000000;
        config->fStep=type==XUI_TABLE_CELL_TYPE_INT ? 1 : 0.1f;
        config->iPrecision=type==XUI_TABLE_CELL_TYPE_INT ? 0 : 3;
        if (id==PRECISION) { config->fMin=-1; config->fMax=9; }
        else if (id==SELECTED) { config->fMin=0; config->fMax=UID_MAX_TABLE_EDITOR_ITEMS; }
        else if (id==STEP || id==RANGE_SPAN) config->fMin=0;
    } else if (type==XUI_TABLE_CELL_TYPE_COLOR) {
        config->bAlphaEnabled=1;
    } else if (type==XUI_TABLE_CELL_TYPE_DATE || type==XUI_TABLE_CELL_TYPE_TIME || type==XUI_TABLE_CELL_TYPE_DATETIME) {
        config->bNullable=1;
        config->bShowSecond=1;
    }
    return 1;
}

static int validateField(xui_widget widget, int row, int column, const char* text, int type, void* user)
{
    xide_form_table_editors_view* view=user;
    uid_table_editor_rule* rule=selectedRule(view);
    if (!rule || row<0 || row>=detailsCount(widget,user) || !text || strlen(text)>UID_MAX_TEXT) return 0;
    int id=view->mode==RULE_FIELDS ? view->fields[row] : -1;
    if (view->mode==RULE_FIELDS && column!=1) return 0;
    if (id==FILE_FILTER) return 0;
    if (view->mode==CHOICES && column==3)
        return canSetDefault(rule,row) && (!strcmp(text,"true") || !strcmp(text,"false"));
    if (type==XUI_TABLE_CELL_TYPE_ENUM) {
        const char* const* options;
        int selected;
        int count=enumOptions(view,rule,id,&options,&selected);
        return optionIndex(options,count,text)>=0;
    }
    if (type==XUI_TABLE_CELL_TYPE_DATE || type==XUI_TABLE_CELL_TYPE_TIME || type==XUI_TABLE_CELL_TYPE_DATETIME) {
        int64_t parsed;
        return !*text || uidTableEditorParseDate(text,dateMode(rule),&parsed);
    }
    if (type==XUI_TABLE_CELL_TYPE_FLOAT || type==XUI_TABLE_CELL_TYPE_INT) {
        if (!*text) return view->mode==RULE_FIELDS;
        char* end;
        const double value=strtod(text,&end);
        xui_table_grid_editor_config_t bounds={0};
        (void)configureField(widget,row,column,type,&bounds,user);
        return end!=text && !*end && value>=bounds.fMin && value<=bounds.fMax &&
               (type!=XUI_TABLE_CELL_TYPE_INT || floor(value)==value);
    }
    if (type==XUI_TABLE_CELL_TYPE_COLOR) return uidCommonParseColor(text,NULL);
    if (view->mode==CHOICES && column==1) return uidCommonParseInteger(text,INT_MIN,INT_MAX,NULL);
    if (id==SELECTED_VALUE) return !*text || uidCommonParseInteger(text,INT_MIN,INT_MAX,NULL);
    if (view->mode==CHOICES && column==0 && strlen(text)>=sizeof(view->propertyValue) &&
        linkedPropertyValues(view,rule,row,0)) {
        status(view,"此选项用于初始值或重置默认值，文字最多支持 1023 个 UTF-8 字节。");
        return 0;
    }
    return view->mode!=CHOICES || column!=0 || *text;
}

static void updateFields(xide_form_table_editors_view* view)
{
    uid_table_editor_rule* rule=selectedRule(view);
    view->fieldCount=0;
    if (rule) {
        int group=editorGroup(rule->type);
        for (int i=0; i<FIELDS; ++i)
            if ((!view->single || i>TYPE) &&
                (ruleFields[i].group==GENERAL || rule->type<0 || ruleFields[i].group==group))
                view->fields[view->fieldCount++]=i;
    }
    if (view->single)
        for (int action=ADD;action<=DOWN;++action)
            (void)xuiWidgetSetEnabled(view->buttons[action],view->mode!=RULE_FIELDS);
    (void)xuiWidgetSetEnabled(view->buttons[OPTIONS],rule && (rule->type<0 || editorGroup(rule->type)==ENUMERATION));
    (void)xuiWidgetSetEnabled(view->buttons[COLORS],rule && (rule->type<0 || editorGroup(rule->type)==COLOR));
    (void)xuiWidgetSetEnabled(view->buttons[EDIT_TEXT],rule && view->mode!=PALETTE);
    (void)xuiWidgetSetEnabled(view->buttons[RESET],rule && view->mode==RULE_FIELDS);
    (void)xuiTableViewRefresh(xuiTableGridGetTableView(view->details));
    (void)xuiTableViewRefresh(view->list);
    xgeRenderRequest();
}

static void resetField(uid_table_editor_rule* rule, int id)
{
    const editor_field* field=&ruleFields[id];
    if (field->flag) *fieldFlags(rule,id)&=~field->flag;
    else if (field->type==XUI_TABLE_CELL_TYPE_TEXT) {
        char** value=(char**)((char*)rule+field->offset);
        free(*value);
        *value=NULL;
    }
}

static int replaceText(char **target,const char *text)
{
    char *copy=*text ? _strdup(text) : NULL;
    if (*text && !copy) return UID_ERROR;
    free(*target);
    *target=copy;
    return UID_OK;
}

static int writeChoiceLabel(xide_form_table_editors_view *view,uid_table_editor_rule *rule,int row,const char *text)
{
    int linked=linkedPropertyValues(view,rule,row,0);
    int result=replaceText(&rule->choices[row].text,text);
    if (result==UID_OK && linked) updatePropertyValues(view,linked,rule->choices[row].text);
    return result;
}

static void writeChoiceValue(xide_form_table_editors_view *view,uid_table_editor_rule *rule,int row,int value)
{
    uid_table_editor_choice *choice=&rule->choices[row];
    if (value==choice->value) return;
    int linked=linkedPropertyValues(view,rule,row,1);
    choice->value=value;
    if (linked&(PROPERTY_VALUE|PROPERTY_DEFAULT)) {
        char text[24];
        snprintf(text,sizeof(text),"%d",value);
        updatePropertyValues(view,linked,text);
    }
    if (linked&EDITOR_DEFAULT) rule->selected_value=value;
}

static file_filter_group* currentFilter(file_filter_editor* editor)
{
    return editor->group>=0 && editor->group<editor->count ? &editor->groups[editor->group] : NULL;
}

static char* copyFilterText(const char* text,size_t size)
{
    char* copy=malloc(size+1);
    if (copy) { memcpy(copy,text,size); copy[size]=0; }
    return copy;
}

static int appendFilter(file_filter_editor* editor,const char* label,size_t length)
{
    char* name=copyFilterText(label,length);
    if (!name) return 0;
    file_filter_group* resized=realloc(editor->groups,(size_t)(editor->count+1)*sizeof(*resized));
    if (!resized) { free(name); return 0; }
    editor->groups=resized;
    editor->groups[editor->count++]=(file_filter_group){.name=name};
    return 1;
}

static int appendFormat(file_filter_group* group,const char* text,size_t length)
{
    char* pattern=copyFilterText(text,length);
    if (!pattern) return 0;
    char** resized=realloc(group->formats,(size_t)(group->count+1)*sizeof(*resized));
    if (!resized) { free(pattern); return 0; }
    group->formats=resized;
    group->formats[group->count++]=pattern;
    return 1;
}

static void freeFilter(file_filter_group* group)
{
    free(group->name);
    for (int i=0;i<group->count;++i) free(group->formats[i]);
    free(group->formats);
}

static int readFormats(file_filter_group* group,const char* start,const char* end)
{
    while (start<end) {
        while (start<end && xideFileFormatSeparator((unsigned char)*start)) ++start;
        const char* next=start;
        while (next<end && !xideFileFormatSeparator((unsigned char)*next)) ++next;
        if (next!=start && !appendFormat(group,start,(size_t)(next-start))) return 0;
        start=next;
    }
    return 1;
}

static int readFilters(file_filter_editor* editor,const char* spec)
{
    if (!spec || !*spec) return 1;
    const char* separator=strchr(spec,'|');
    if (!separator) return appendFilter(editor,"文件",strlen("文件")) &&
        readFormats(&editor->groups[0],spec,spec+strlen(spec));

    while (separator) {
        const char* end=strchr(separator+1,'|');
        if (!end) end=separator+1+strlen(separator+1);
        if (!appendFilter(editor,spec,(size_t)(separator-spec)) ||
            !readFormats(&editor->groups[editor->count-1],separator+1,end)) return 0;
        if (!*end) break;
        spec=end+1;
        separator=strchr(spec,'|');
    }
    return 1;
}

static char* filterSpec(const file_filter_editor* editor)
{
    size_t bytes=1;
    for (int i=0;i<editor->count;++i) {
        const file_filter_group* group=&editor->groups[i];
        bytes+=strlen(group->name)+1+(i!=0);
        for (int j=0;j<group->count;++j) bytes+=strlen(group->formats[j])+(j!=0);
    }
    char* spec=malloc(bytes);
    if (!spec) return NULL;
    char* end=spec;
    for (int i=0;i<editor->count;++i) {
        const file_filter_group* group=&editor->groups[i];
        if (i) *end++='|';
        size_t length=strlen(group->name);
        memcpy(end,group->name,length);
        end+=length;
        *end++='|';
        for (int j=0;j<group->count;++j) {
            if (j) *end++=';';
            length=strlen(group->formats[j]);
            memcpy(end,group->formats[j],length);
            end+=length;
        }
    }
    *end=0;
    return spec;
}

static void filterStatus(file_filter_editor* editor,const char* text)
{
    (void)xuiLabelSetText(editor->status,text);
    xgeRenderRequest();
}

static int storeFilterFields(file_filter_editor* editor,int skipFormat)
{
    file_filter_group* group=currentFilter(editor);
    if (!group) return 1;
    const char* name=xuiInputGetText(editor->name);
    const char* pattern=editor->format>=0 && !skipFormat ? xuiInputGetText(editor->pattern) : NULL;
    char* nextName=NULL;
    char* nextFormat=NULL;
    if (strcmp(name,group->name) && (strlen(name)>UID_MAX_TEXT || strpbrk(name,"|\r\n"))) {
        filterStatus(editor,"请输入单行筛选名称。");
        return 0;
    }
    if (pattern && strcmp(pattern,group->formats[editor->format])) {
        const unsigned char* end=(const unsigned char*)pattern;
        while (*end && *end!='|' && !xideFileFormatSeparator(*end)) ++end;
        if (end==(const unsigned char*)pattern || *end || strlen(pattern)>UID_MAX_TEXT) {
            filterStatus(editor,"每个条目填写一种格式。");
            return 0;
        }
        nextFormat=_strdup(pattern);
        if (!nextFormat) goto failed;
    }
    if (strcmp(name,group->name)) {
        nextName=_strdup(name);
        if (!nextName) goto failed;
        free(group->name);
        group->name=nextName;
    }
    if (nextFormat) {
        free(group->formats[editor->format]);
        group->formats[editor->format]=nextFormat;
    }
    return 1;
failed:
    free(nextFormat);
    filterStatus(editor,"无法保存筛选项。");
    return 0;
}

static const char* filterListText(xui_widget list,int index,void* user)
{
    file_filter_editor* editor=user;
    if (list==editor->list) {
        if (index<0 || index>=editor->count) return "";
        const file_filter_group* group=&editor->groups[index];
        return *group->name ? group->name : group->count ? group->formats[0] : "未命名筛选项";
    }
    const file_filter_group* group=currentFilter(editor);
    return group && index>=0 && index<group->count ? group->formats[index] : "";
}

static void refreshFilters(file_filter_editor* editor)
{
    file_filter_group* group=currentFilter(editor);
    int hasFormat=group && editor->format>=0 && editor->format<group->count;
    editor->loading=1;
    (void)xuiListViewSetVirtualItems(editor->list,editor->count,filterListText,editor);
    (void)xuiListViewSetSelected(editor->list,editor->group);
    (void)xuiListViewSetVirtualItems(editor->formats,group ? group->count : 0,filterListText,editor);
    (void)xuiListViewSetSelected(editor->formats,editor->format);
    (void)xuiInputSetText(editor->name,group ? group->name : "");
    (void)xuiInputSetText(editor->pattern,hasFormat ? group->formats[editor->format] : "");
    (void)xuiWidgetSetEnabled(editor->name,group!=NULL);
    (void)xuiWidgetSetEnabled(editor->pattern,hasFormat);
    (void)xuiWidgetSetEnabled(editor->preset,group!=NULL);
    (void)xuiWidgetSetEnabled(editor->buttons[FILTER_REMOVE],group!=NULL);
    (void)xuiWidgetSetEnabled(editor->buttons[FILTER_UP],editor->group>0);
    (void)xuiWidgetSetEnabled(editor->buttons[FILTER_DOWN],group && editor->group+1<editor->count);
    (void)xuiWidgetSetEnabled(editor->buttons[FORMAT_ADD],group!=NULL);
    (void)xuiWidgetSetEnabled(editor->buttons[FORMAT_REMOVE],hasFormat);
    if (group) (void)xuiListViewEnsureVisible(editor->list,editor->group);
    if (hasFormat) (void)xuiListViewEnsureVisible(editor->formats,editor->format);
    editor->loading=0;
    filterStatus(editor,"");
}

static void selectFilterItem(xui_widget list,int index,void* user)
{
    file_filter_editor* editor=user;
    if (editor->loading || index<0) return;
    int groups=list==editor->list;
    file_filter_group* group=currentFilter(editor);
    if (groups ? index>=editor->count : !group || index>=group->count) return;
    if (!storeFilterFields(editor,0)) {
        editor->loading=1;
        (void)xuiListViewSetSelected(list,groups ? editor->group : editor->format);
        editor->loading=0;
        return;
    }
    if (groups) {
        editor->group=index;
        editor->format=currentFilter(editor)->count ? 0 : -1;
    } else editor->format=index;
    refreshFilters(editor);
}

static void closeFilterEditor(xide_form_table_editors_view* view)
{
    file_filter_editor* editor=&view->filter;
    if (xideDialogIsOpen(editor->window)) (void)xideDialogSetOpen(editor->window,0);
    for (int i=0;i<editor->count;++i) freeFilter(&editor->groups[i]);
    free(editor->groups);
    editor->groups=NULL;
    free(editor->initial);
    editor->initial=NULL;
    editor->count=0;
    editor->group=editor->format=-1;
}

static void destroyFilterEditor(xide_form_table_editors_view* view)
{
    file_filter_editor* editor=&view->filter;
    closeFilterEditor(view);
    if (editor->window) {
        const xui_widget controls[]={editor->list,editor->formats,editor->name,editor->pattern,editor->preset,editor->status};
        for (size_t i=0;i<sizeof(controls)/sizeof(*controls);++i)
            if (controls[i] && !xuiWidgetGetParent(controls[i])) (void)xuiWidgetDestroy(controls[i]);
        for (int i=0;i<FILTER_BUTTONS;++i)
            if (editor->buttons[i] && !xuiWidgetGetParent(editor->buttons[i])) (void)xuiWidgetDestroy(editor->buttons[i]);
        xideDialogDestroy(editor->window);
    }
    *editor=(file_filter_editor){0};
}

static void cancelFilterEditor(xui_widget widget,void* user)
{
    (void)widget;
    closeFilterEditor(user);
}

static void applyFilterEditor(xide_form_table_editors_view* view)
{
    file_filter_editor* editor=&view->filter;
    char* spec=filterSpec(editor);
    if (!spec) { filterStatus(editor,"无法保存筛选项。"); return; }
    if (!strcmp(spec,editor->initial)) {
        free(spec);
        closeFilterEditor(view);
        return;
    }
    for (int i=0;i<editor->count;++i) if (!editor->groups[i].count) {
        free(spec);
        filterStatus(editor,"请为每个筛选项添加格式，或删除空筛选项。");
        return;
    }
    uid_table_editor_rule* rule=selectedRule(view);
    if (!rule || view->selected!=editor->rule || strlen(spec)>UID_MAX_TEXT) {
        free(spec);
        filterStatus(editor,"无法保存筛选项，请检查总长度。");
        return;
    }
    free(rule->filter);
    rule->filter=*spec ? spec : NULL;
    if (!rule->filter) free(spec);
    closeFilterEditor(view);
    updateFields(view);
}

static void editFilterList(xui_widget widget,void* user)
{
    xide_form_table_editors_view* view=user;
    file_filter_editor* editor=&view->filter;
    if (!xideDialogIsOpen(editor->window)) return;
    int action=0;
    while (action<FILTER_BUTTONS && widget!=editor->buttons[action]) ++action;
    if (action==FILTER_BUTTONS) return;
    if (action==FILTER_CANCEL) { closeFilterEditor(view); return; }
    file_filter_group* group=currentFilter(editor);
    if (action!=FILTER_REMOVE && !storeFilterFields(editor,action==FORMAT_REMOVE)) return;
    if (action==FILTER_APPLY) { applyFilterEditor(view); return; }
    if (action==FILTER_ADD) {
        if (!appendFilter(editor,"文件",strlen("文件"))) { filterStatus(editor,"无法添加筛选项。"); return; }
        editor->group=editor->count-1;
        editor->format=-1;
    } else if (!group) return;
    else if (action==FILTER_REMOVE) {
        freeFilter(group);
        --editor->count;
        memmove(group,group+1,(size_t)(editor->count-editor->group)*sizeof(*group));
        if (editor->group>=editor->count) --editor->group;
        group=currentFilter(editor);
        editor->format=group && group->count ? 0 : -1;
    } else if (action==FORMAT_ADD) {
        int preset=xuiComboBoxGetSelected(editor->preset);
        const char* pattern=xideFileFormatPatterns[preset>=0 && preset<XIDE_FILE_FORMAT_COUNT ? preset : 0];
        if (!appendFormat(group,pattern,strlen(pattern))) { filterStatus(editor,"无法添加格式。"); return; }
        editor->format=group->count-1;
    } else if (action==FORMAT_REMOVE) {
        if (editor->format<0 || editor->format>=group->count) return;
        free(group->formats[editor->format]);
        --group->count;
        memmove(group->formats+editor->format,group->formats+editor->format+1,
                (size_t)(group->count-editor->format)*sizeof(*group->formats));
        if (editor->format>=group->count) --editor->format;
    } else {
        int next=editor->group+(action==FILTER_UP ? -1 : 1);
        if (next<0 || next>=editor->count) return;
        file_filter_group moved=*group;
        *group=editor->groups[next];
        editor->groups[next]=moved;
        editor->group=next;
    }
    refreshFilters(editor);
    xui_widget input=action==FILTER_ADD ? editor->name : action==FORMAT_ADD ? editor->pattern : NULL;
    if (input) {
        (void)xuiSetFocusWidget(view->app->context,input);
        (void)xuiInputSelectAll(input);
    }
}

static int createFilterEditor(xide_form_table_editors_view* view)
{
    file_filter_editor* editor=&view->filter;
    xui_context context=view->app->context;
    xui_font font=view->app->uiFont;
    int result=xideDialogCreate(view->app,&editor->window,"编辑文件筛选",510,485,16);
    if (!result) result=xideDialogFormBegin(editor->window,420,430);
    xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=font};
    xui_input_desc_t input={.iSize=sizeof(input),.pFont=font};
    xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=font};
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=font};
    if (!result) result=xuiListViewCreate(context,&editor->list,&list);
    if (!result) result=xuiListViewCreate(context,&editor->formats,&list);
    if (!result) result=xuiInputCreate(context,&editor->name,&input);
    if (!result) result=xuiInputCreate(context,&editor->pattern,&input);
    if (!result) result=xuiComboBoxCreate(context,&editor->preset,&combo);
    if (!result) result=xuiLabelCreate(context,&editor->status,&label);
    if (!result) result=xuiWidgetSetAccessibleName(editor->list,"筛选项列表");
    if (!result) result=xuiWidgetSetAccessibleName(editor->formats,"格式列表");
    if (!result) result=xuiWidgetSetAccessibleName(editor->name,"筛选名称");
    if (!result) result=xuiWidgetSetAccessibleName(editor->pattern,"匹配格式");
    if (!result) result=xuiWidgetSetAccessibleName(editor->preset,"常用格式");
    if (!result) result=xuiComboBoxSetItems(editor->preset,(const char**)xideFileFormatLabels,XIDE_FILE_FORMAT_COUNT);
    if (!result) result=xuiComboBoxSetSelected(editor->preset,0);
    if (!result) result=xuiListViewSetSelect(editor->list,selectFilterItem,editor);
    if (!result) result=xuiListViewSetSelect(editor->formats,selectFilterItem,editor);
    static const char* const buttons[]={"添加筛选项","删除筛选项","上移","下移","添加格式","删除格式","取消","确定"};
    for (int i=0;!result && i<FILTER_BUTTONS;++i) {
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=font,.sText=buttons[i]};
        result=xuiButtonCreate(context,&editor->buttons[i],&button);
        if (!result) result=xuiButtonSetClick(editor->buttons[i],editFilterList,view);
    }
    if (!result) result=xuiButtonSetSemantic(editor->buttons[FILTER_APPLY],XUI_BUTTON_SEMANTIC_PRIMARY);
    if (!result) result=xideDialogFormBlock(editor->window,editor->list,90,1);
    if (!result) result=xideDialogFormRow(editor->window,editor->buttons,4,30,0);
    if (!result) result=xideDialogFormField(editor->window,"筛选名称",editor->name,NULL,NULL);
    if (!result) result=xideDialogFormBlock(editor->window,editor->formats,90,1);
    if (!result) result=xideDialogFormField(editor->window,"匹配格式",editor->pattern,NULL,NULL);
    xui_widget formats[]={editor->preset,editor->buttons[FORMAT_ADD],editor->buttons[FORMAT_REMOVE]};
    if (!result) result=xideDialogFormRow(editor->window,formats,3,32,1);
    if (!result) result=xideDialogFormBlock(editor->window,editor->status,24,0);
    if (!result) result=xideDialogFormActions(editor->window,editor->buttons+FILTER_CANCEL,2);
    if (!result) result=xideDialogFormEnd(editor->window);
    return result ? result : xideDialogSetCancel(editor->window,cancelFilterEditor,view);
}

static int openFilterEditor(xide_form_table_editors_view* view)
{
    uid_table_editor_rule* rule=selectedRule(view);
    file_filter_editor* editor=&view->filter;
    if (!rule || xideDialogIsOpen(editor->window)) return 0;
    editor->rule=view->selected;
    if (readFilters(editor,rule->filter)) editor->initial=filterSpec(editor);
    if (editor->initial && (editor->window || createFilterEditor(view)==XUI_OK) &&
        xideDialogSetFocusRestore(editor->window,xuiTableGridGetTableView(view->details))==XUI_OK) {
        editor->group=editor->count ? 0 : -1;
        editor->format=editor->count && editor->groups[0].count ? 0 : -1;
        (void)xuiComboBoxSetSelected(editor->preset,0);
        refreshFilters(editor);
        if (xideDialogSetOpen(editor->window,1)==XUI_OK) return 1;
    }
    destroyFilterEditor(view);
    status(view,"无法打开文件筛选编辑器。");
    return 0;
}

static void writeRuleField(xide_form_table_editors_view* view, uid_table_editor_rule* rule, int id, const char* text, int type)
{
    const editor_field* field=&ruleFields[id];
    void* value=(char*)rule+field->offset;
    if (type==XUI_TABLE_CELL_TYPE_ENUM) {
        const char* const* choices;
        int previous;
        int count=enumOptions(view,rule,id,&choices,&previous);
        int selected=optionIndex(choices,count,text);
        if (id==ROW) rule->row=selected ? view->rows.items[selected-1].id : 0;
        else if (id==COLUMN) rule->column=selected ? view->columns.items[selected-1].id : 0;
        else if (id==TYPE) rule->type=selected-1;
        else if (!selected) resetField(rule,id);
        else {
            *fieldFlags(rule,id)|=field->flag;
            *(int*)value=id==DATE_MODE ? selected-1 : selected==1;
        }
    } else if (!*text) resetField(rule,id);
    else if (type==XUI_TABLE_CELL_TYPE_TEXT) {
        if (replaceText(value,text)!=UID_OK) status(view,"无法保存字段文本。");
    } else {
        *fieldFlags(rule,id)|=field->flag;
        if (id==RANGE_SPAN) rule->span=(int64_t)llround(strtod(text,NULL)*1000.0);
        else if (type==XUI_TABLE_CELL_TYPE_FLOAT) *(double*)value=strtod(text,NULL);
        else if (type==XUI_TABLE_CELL_TYPE_INT) *(int*)value=(int)strtol(text,NULL,10)-(id==SELECTED);
        else (void)uidTableEditorParseDate(text,dateMode(rule),value);
    }
}

static void writeField(xui_widget widget, int row, int column, const char* text, int type, void* user)
{
    xide_form_table_editors_view* view=user;
    if (!validateField(widget,row,column,text,type,user)) return;
    uid_table_editor_rule* rule=selectedRule(view);
    if (view->mode==RULE_FIELDS) {
        int id=view->fields[row];
        writeRuleField(view,rule,id,text,fieldType(rule,id));
    } else if (view->mode==PALETTE) {
        (void)uidCommonParseColor(text,&rule->palette[row]);
    } else if (!column) {
        if (writeChoiceLabel(view,rule,row,text)!=UID_OK) { status(view,"无法保存选项文字。"); return; }
    } else if (column==1) writeChoiceValue(view,rule,row,(int)strtol(text,NULL,10));
    else if (column==2) rule->choices[row].enabled=!strcmp(text,"true");
    else setDefault(rule,row,!strcmp(text,"true"));
    updateFields(view);
}

static char **textTarget(xide_form_table_editors_view *view,int row,int column,const char **title)
{
    uid_table_editor_rule *rule=selectedRule(view);
    if (!rule || row<0) return NULL;
    if (view->mode==CHOICES && column==0 && row<rule->choice_count) {
        *title="选项文字";
        return &rule->choices[row].text;
    }
    if (view->mode!=RULE_FIELDS || column!=1 || row>=view->fieldCount) return NULL;
    int id=view->fields[row];
    if (id==FILE_FILTER) return NULL;
    const editor_field *field=&ruleFields[id];
    if (field->type!=XUI_TABLE_CELL_TYPE_TEXT) return NULL;
    *title=field->label;
    return (char**)((char*)rule+field->offset);
}

static int applyFullText(const char *text,void *user)
{
    xide_form_table_editors_view *view=user;
    if (!xideFormTableEditorsViewIsOpen(view) || view->selected!=view->textRule || view->mode!=view->textMode)
        return UID_INVALID;
    const char *title;
    int column=view->mode==CHOICES ? 0 : 1;
    char **target=textTarget(view,view->textRow,column,&title);
    if (!target || !validateField(view->details,view->textRow,column,text,XUI_TABLE_CELL_TYPE_TEXT,view))
        return UID_INVALID;
    int result=view->mode==CHOICES ? writeChoiceLabel(view,selectedRule(view),view->textRow,text)
                                   : replaceText(target,text);
    if (result==UID_OK) updateFields(view);
    return result;
}

static int openFullText(xide_form_table_editors_view *view,int row,int column)
{
    if (view->mode==RULE_FIELDS && column==1 && row>=0 && row<view->fieldCount && view->fields[row]==FILE_FILTER)
        return openFilterEditor(view);
    const char *title;
    char **target=textTarget(view,row,column,&title);
    if (!target) { status(view,"请选择要编辑的文本行。"); return 0; }
    if (xideFormTextViewIsOpen(view->textView)) return 0;
    view->textRule=view->selected;
    view->textMode=view->mode;
    view->textRow=row;
    if (xideFormTextViewOpenDraft(&view->textView,view->app,title,*target,
        xuiTableGridGetTableView(view->details),applyFullText,view)==UID_OK) return 1;
    status(view,"无法打开全文编辑器。");
    return 0;
}

static int editFullCell(xui_widget widget,int row,int column,const xui_table_view_cell_t *cell,xui_rect_t anchor,void *user)
{
    (void)widget;
    (void)anchor;
    return (cell->iType==XUI_TABLE_CELL_TYPE_CUSTOM || cell->iType==XUI_TABLE_CELL_TYPE_PICKER) && openFullText(user,row,column);
}

static int showMode(xide_form_table_editors_view* view, int mode)
{
    static const xui_table_view_column_t fields[]={ {.sTitle="属性",.fWidth=160}, {.sTitle="值",.fWidth=202} };
    static const xui_table_view_column_t choices[]={ {.sTitle="选项",.fWidth=150}, {.sTitle="值",.fWidth=76},
        {.sTitle="可用",.fWidth=58}, {.sTitle="默认",.fWidth=62} };
    static const xui_table_view_column_t colors[]={ {.sTitle="调色板",.fWidth=350} };
    const xui_table_view_column_t* headings=mode==CHOICES ? choices : mode==PALETTE ? colors : fields;
    int count=mode==CHOICES ? 4 : mode==PALETTE ? 1 : 2;
    int previous=view->mode;
    view->mode=mode;
    if (xuiTableGridSetColumnsCopy(view->details,headings,count)!=XUI_OK) { view->mode=previous; return 0; }
    (void)xuiTableGridSetEditMode(view->details,mode==CHOICES ? XUI_TABLE_GRID_EDIT_QUICK : XUI_TABLE_GRID_EDIT_DISPLAY);
    (void)xuiButtonSetText(view->buttons[OPTIONS],mode==CHOICES ? "返回规则" : "编辑选项");
    (void)xuiButtonSetText(view->buttons[COLORS],mode==PALETTE ? "返回规则" : "编辑调色板");
    const char* addRule=view->cellRow ? "添加单元格规则" : "添加规则";
    (void)xuiButtonSetText(view->buttons[ADD],mode==CHOICES ? "添加选项" : mode==PALETTE ? "添加颜色" : addRule);
    (void)xuiTableViewSetOffset(xuiTableGridGetTableView(view->details),0,0);
    updateFields(view);
    if (mode==RULE_FIELDS && view->cellRow) {
        char message[192];
        snprintf(message,sizeof(message),"第 %d 行，第 %d 列。规则从上到下应用，列设置最后生效。",
                 scopedIndex(view,ROW,view->cellRow),scopedIndex(view,COLUMN,view->cellColumn));
        status(view,message);
    } else status(view,mode==CHOICES ? "勾选一行可设为默认项。按值匹配时，重复值采用第一个可用选项。" :
                         mode==PALETTE ? "点击颜色打开取色器。" : view->single ? "" : "规则从上到下应用，列设置最后生效。");
    return 1;
}

static void selectRule(xui_widget widget, int row, int column, int mode, void* user)
{
    (void)column;
    (void)mode;
    xide_form_table_editors_view* view=user;
    if (!xuiTableGridEndEdit(view->details,1)) {
        (void)xuiTableViewSetSelectedRow(widget,view->selected);
        return;
    }
    view->selected=row;
    if (view->mode!=RULE_FIELDS) (void)showMode(view,RULE_FIELDS);
    else updateFields(view);
}

static int editList(xide_form_table_editors_view* view, int action)
{
    uid_table_editor_rule* rule=selectedRule(view);
    int rules=view->mode==RULE_FIELDS;
    if (!rules && !rule) return 0;
    xui_widget table=rules ? view->list : xuiTableGridGetTableView(view->details);
    int index=xuiTableViewGetSelectedRow(table), destination=index+(action==UP ? -1 : 1);
    int* count=rules ? &view->rules.count : view->mode==CHOICES ? &rule->choice_count : &rule->palette_count;
    void* items=rules ? (void*)view->rules.items : view->mode==CHOICES ? (void*)rule->choices : (void*)rule->palette;
    size_t itemSize=rules ? sizeof(view->rules.items[0]) : view->mode==CHOICES ? sizeof(rule->choices[0]) : sizeof(rule->palette[0]);
    if (action==ADD) {
        if (*count==(rules ? UID_MAX_TABLE_EDITORS : UID_MAX_TABLE_EDITOR_ITEMS)) { status(view,"已达到此列表的上限。"); return 0; }
        index=*count;
        if (rules) view->rules.items[index]=(uid_table_editor_rule){
            .row=view->cellRow,.column=view->cellColumn,.type=view->cellType,.selected=-1};
        else if (view->mode==CHOICES) {
            char* title=_strdup("新选项");
            if (!title) return 0;
            rule->choices[index]=(uid_table_editor_choice){title,index,1};
        } else rule->palette[index]=0x317ED6FFu;
        ++*count;
    } else if (index<0 || index>=*count) return 0;
    else if (action==REMOVE) {
        if (rules) uidTableEditorRuleClear(&view->rules.items[index]);
        else if (view->mode==CHOICES) {
            free(rule->choices[index].text);
            if (rule->selected==index) rule->selected=-1;
            else if (rule->selected>index) --rule->selected;
        }
        --*count;
        memmove((char*)items+(size_t)index*itemSize,(char*)items+(size_t)(index+1)*itemSize,(size_t)(*count-index)*itemSize);
        if (index==*count) --index;
    } else {
        if (destination<0 || destination>=*count) return 0;
        if (rules) {
            uid_table_editor_rule swap=view->rules.items[destination];
            view->rules.items[destination]=view->rules.items[index];
            view->rules.items[index]=swap;
        } else if (view->mode==CHOICES) {
            uid_table_editor_choice swap=rule->choices[destination];
            rule->choices[destination]=rule->choices[index];
            rule->choices[index]=swap;
            if (rule->selected==index) rule->selected=destination;
            else if (rule->selected==destination) rule->selected=index;
        } else {
            uint32_t swap=rule->palette[destination];
            rule->palette[destination]=rule->palette[index];
            rule->palette[index]=swap;
        }
        index=destination;
    }
    if (rules) view->selected=index;
    updateFields(view);
    (void)xuiTableViewSetSelectedRow(table,index);
    if (rules && action==ADD) (void)xuiTableViewEnsureCellVisible(table,index,0);
    if (!rules && action==ADD) (void)xuiTableGridBeginEdit(view->details,index,0);
    return 1;
}

static void handleAction(xui_widget widget, void* user)
{
    xide_form_table_editors_view* view=user;
    int action=0;
    while (action<BUTTONS && widget!=view->buttons[action]) ++action;
    if (action==CANCEL) {
        closeFilterEditor(view);
        (void)xuiTableGridEndEdit(view->details,0);
        (void)xideDialogSetOpen(view->window,0);
        return;
    }
    if (action==BUTTONS || !xuiTableGridEndEdit(view->details,1)) return;
    if (action<=DOWN) { (void)editList(view,action); return; }
    if (action==OPTIONS || action==COLORS) {
        int mode=action==OPTIONS ? CHOICES : PALETTE;
        if (!showMode(view,view->mode==mode ? RULE_FIELDS : mode)) status(view,"无法切换编辑视图。");
        return;
    }
    if (action==EDIT_TEXT) {
        int row=xuiTableViewGetSelectedRow(xuiTableGridGetTableView(view->details));
        (void)openFullText(view,row,view->mode==CHOICES ? 0 : 1);
        return;
    }
    if (action==RESET) {
        int row=xuiTableViewGetSelectedRow(xuiTableGridGetTableView(view->details));
        uid_table_editor_rule* rule=selectedRule(view);
        if (rule && row>=0 && row<view->fieldCount) { resetField(rule,view->fields[row]); updateFields(view); }
        return;
    }
    if (view->single) {
        uid_table_editor_rule *rule=selectedRule(view);
        if (!rule || !uidTableEditorRuleValid(rule)) { status(view,"请检查数值、日期和选项范围。"); return; }
        uid_grid_property *property=view->targetProperty;
        uidTableEditorRuleClear(&property->editor);
        property->editor=*rule;
        property->editor.type=-1;
        strcpy(property->value,view->propertyValue);
        strcpy(property->initial,view->propertyDefault);
        view->rules.count=0;
        (void)xideDialogSetOpen(view->window,0);
        if (view->applied) view->applied(view->applyUser);
        return;
    }
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        status(view,"窗体已更新，请重新打开编辑器配置。");
        return;
    }
    char* json=NULL;
    int result=uidTableEditorRulesWrite(&view->rules,&json);
    if (result==UID_OK && strcmp(view->initialRules,json))
        result=uidSetProperty(view->model,view->node,"editorConfigs",uidArray(json));
    uidFree(json);
    if (result==UID_OK) (void)xideDialogSetOpen(view->window,0);
    else status(view,"无法应用规则，请检查数值或日期范围。");
}

static int createView(xide_form_table_editors_view* view, xide_app* app)
{
    view->app=app;
    int result=xideDialogCreate(app,&view->window,view->single ? "配置属性值编辑器" : "配置单元格编辑器",850,465,16);
    if (!result) result=xideDialogFormBegin(view->window,765,410);
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=app->uiFont,.sText=""};
    if (!result) result=xuiLabelCreate(app->context,&view->status,&label);
    if (!result) result=xideDialogFormBlock(view->window,view->status,23,0);
    if (!result) result=xuiTableViewCreate(app->context,&view->list,NULL);
    if (!result && app->uiFont) result=xuiTableViewSetFont(view->list,app->uiFont);
    static const xui_table_view_column_t rules[]={ {.sTitle="应用范围",.fWidth=198}, {.sTitle="匹配类型",.fWidth=130} };
    if (!result) result=xuiTableViewSetColumnsCopy(view->list,rules,2);
    if (!result) result=xuiTableViewSetSelectionMode(view->list,XUI_TABLE_VIEW_SELECTION_ROW);
    if (!result) result=xuiTableViewSetAdapter(view->list,ruleCount,ruleCell,view);
    if (!result) result=xuiTableViewSetSelect(view->list,selectRule,view);
    if (!result) result=xuiTableGridCreate(app->context,&view->details,NULL);
    if (!result && app->uiFont) result=xuiTableGridSetFont(view->details,app->uiFont);
    if (!result) result=xuiTableGridSetAdapter(view->details,detailsCount,detailsCell,writeField,view);
    if (!result) result=xuiTableGridSetValidate(view->details,validateField,view);
    if (!result) result=xuiTableGridSetEditor(view->details,editFullCell,view);
    if (!result) result=xuiTableGridSetEditorConfig(view->details,configureField,view);
    if (!result) result=xuiTableGridSetSelectionMode(view->details,XUI_TABLE_VIEW_SELECTION_ROW);
    const char* const labels[]={"添加规则","删除","上移","下移","编辑选项","编辑调色板","编辑全文","恢复所选字段","取消","应用"};
    for (int i=0; !result && i<BUTTONS; ++i) {
        xui_button_desc_t desc={.iSize=sizeof(desc),.pFont=app->uiFont,.sText=labels[i]};
        result=xuiButtonCreate(app->context,&view->buttons[i],&desc);
        if (!result) result=xuiButtonSetClick(view->buttons[i],handleAction,view);
    }
    if (!result) result=xideDialogFormRow(view->window,view->buttons,OPTIONS,31,0);
    if (!result) result=xideDialogFormRow(view->window,view->buttons+OPTIONS,RESET-OPTIONS,31,0);
    xui_widget panes[]={view->list,view->details};
    if (!result) result=view->single ? xideDialogFormBlock(view->window,view->details,290,1) :
        xideDialogFormRow(view->window,panes,2,290,1);
    if (!result) result=xideDialogFormActions(view->window,view->buttons+RESET,3);
    if (!result) result=xideDialogFormEnd(view->window);
    return result;
}

static void clearModel(xide_form_table_editors_view* view)
{
    uidFree(view->initialRules);
    view->initialRules=NULL;
    for (int i=1; i<=view->columns.count; ++i) {
        free((void*)view->columnLabels[i]);
        view->columnLabels[i]=NULL;
    }
    uidTableEditorRulesClear(&view->rules);
    uidTableRowsClear(&view->rows);
    uidTableColumnsClear(&view->columns);
}

static int selectCellRule(xide_form_table_editors_view* view, int row, int columnId)
{
    view->cellRow=0;
    view->cellColumn=0;
    view->cellType=UID_COLUMN_NUMBER;
    view->selected=view->rules.count ? 0 : -1;
    int column=scopedIndex(view,COLUMN,columnId)-1;
    if (row<0 || row>=view->rows.count || column<0) return UID_OK;

    uid_value cells;
    int result=uidGetProperty(view->model,view->node,"cellStyles",&cells);
    if (result!=UID_OK) return result;
    uid_table_styles styles={0};
    result=uidTableStylesRead(cells.text,1,&styles);
    if (result==UID_OK) {
        view->cellRow=view->rows.items[row].id;
        view->cellColumn=columnId;
        const uid_table_style* style=uidTableStyleFind(&styles,view->cellRow,view->cellColumn);
        view->cellType=style && style->type>=0 ? style->type : view->columns.items[column].type;
        view->selected=-1;
        for (int i=view->rules.count-1; i>=0; --i) {
            const uid_table_editor_rule* rule=&view->rules.items[i];
            if (rule->row==view->cellRow && rule->column==view->cellColumn &&
                (rule->type<0 || rule->type==view->cellType)) {
                view->selected=i;
                break;
            }
        }
    }
    uidTableStylesClear(&styles);
    return result;
}

int xideFormTableEditorsViewOpen(xide_form_table_editors_view** owner, xide_app* app, uid_document* model,
                               uid_id node, xui_widget focus, int row, int columnId)
{
    xide_form_table_editors_view* view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->selected=-1;
        if (createView(view,app)!=XUI_OK) { xideFormTableEditorsViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormTableEditorsViewIsOpen(view)) return UID_BUSY;
    (void)xuiTableGridEndEdit(view->details,0);
    view->selected=-1;
    clearModel(view);
    uid_value rows, columns, rules;
    if (uidGetProperty(model,node,"rows",&rows)!=UID_OK || uidGetProperty(model,node,"columns",&columns)!=UID_OK ||
        uidGetProperty(model,node,"editorConfigs",&rules)!=UID_OK) return UID_INVALID;
    int result=uidTableRowsRead(rows.text,&view->rows);
    if (result==UID_OK) result=uidTableColumnsRead(columns.text,&view->columns);
    if (result==UID_OK) result=uidTableEditorRulesRead(rules.text,&view->rules);
    if (result==UID_OK) result=uidTableEditorRulesWrite(&view->rules,&view->initialRules);
    if (result!=UID_OK) return result;
    view->rowLabels[0]="全部行";
    view->columnLabels[0]="全部列";
    for (int i=0; i<view->rows.count; ++i) {
        snprintf(view->rowNames[i],sizeof(view->rowNames[i]),"第 %d 行",i+1);
        view->rowLabels[i+1]=view->rowNames[i];
    }
    for (int i=0; i<view->columns.count; ++i) {
        char title[UID_MAX_TEXT+48];
        snprintf(title,sizeof(title),"%d · %s",i+1,view->columns.items[i].title);
        view->columnLabels[i+1]=_strdup(title);
        if (!view->columnLabels[i+1]) return UID_ERROR;
    }
    view->model=model;
    view->node=node;
    view->modelId=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    result=selectCellRule(view,row,columnId);
    if (result!=UID_OK) return result;
    if (!showMode(view,RULE_FIELDS)) return UID_ERROR;
    if (!view->rules.count && !view->cellRow) status(view,"添加规则后选择适用的行、列与类型。");
    (void)xuiTableViewSetOffset(view->list,0,0);
    (void)xuiTableViewSetSelectedRow(view->list,view->selected);
    (void)xideDialogSetFocusRestore(view->window,focus);
    if (xideDialogSetOpen(view->window,1)!=XUI_OK) return UID_ERROR;
    if (view->cellRow && view->selected>=0) (void)xuiTableViewEnsureCellVisible(view->list,view->selected,0);
    return UID_OK;
}

int xideFormPropertyValueEditorOpen(xide_form_table_editors_view **owner,xide_app *app,
                                   uid_grid_property *property,xui_widget focus,
                                   void (*applied)(void *),void *user)
{
    xide_form_table_editors_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->single=1;
        if (createView(view,app)!=XUI_OK) { xideFormTableEditorsViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormTableEditorsViewIsOpen(view)) return UID_BUSY;
    (void)xuiTableGridEndEdit(view->details,0);
    uidTableEditorRulesClear(&view->rules);
    int result=uidTableEditorRuleCopy(&property->editor,&view->rules.items[0]);
    if (result) return result;
    view->rules.count=1;
    view->rules.items[0].type=property->type;
    view->selected=0;
    view->targetProperty=property;
    strcpy(view->propertyValue,property->value);
    strcpy(view->propertyDefault,property->initial);
    view->applied=applied;
    view->applyUser=user;
    if (!showMode(view,RULE_FIELDS)) return UID_ERROR;
    (void)xideDialogSetFocusRestore(view->window,focus);
    return xideDialogSetOpen(view->window,1)==XUI_OK ? UID_OK : UID_ERROR;
}

int xideFormTableEditorsViewIsOpen(const xide_form_table_editors_view* view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormTableEditorsViewDestroy(xide_form_table_editors_view* view)
{
    if (!view) return;
    destroyFilterEditor(view);
    xideFormTextViewDestroy(view->textView);
    for (int i=0; i<BUTTONS; ++i)
        if (view->buttons[i] && !xuiWidgetGetParent(view->buttons[i])) (void)xuiWidgetDestroy(view->buttons[i]);
    xui_widget controls[]={view->list,view->details,view->status};
    for (size_t i=0; i<sizeof(controls)/sizeof(*controls); ++i)
        if (controls[i] && !xuiWidgetGetParent(controls[i])) (void)xuiWidgetDestroy(controls[i]);
    if (view->window) xideDialogDestroy(view->window);
    clearModel(view);
    free(view);
}
