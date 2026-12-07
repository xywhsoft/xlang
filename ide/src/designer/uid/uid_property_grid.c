#include "uid_property_grid.h"
#include "uid_table_fields.h"
#include "uid_internal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

int uidGridCategoryIndex(const uid_grid_data *data,const char *id)
{
    for (int i=0;i<data->category_count;++i)
        if (!strcmp(data->categories[i].id,id)) return i;
    return -1;
}

int uidGridPropertyIndex(const uid_grid_data *data,const char *id)
{
    for (int i=0;i<data->property_count;++i)
        if (!strcmp(data->properties[i].id,id)) return i;
    return -1;
}

#define KIND(ID,TYPE,LABEL,LEGACY) [ID]={XUI_TABLE_CELL_TYPE_##TYPE,LABEL},
static const struct { int native; const char *name; } types[]={UID_TABLE_COLUMN_TYPES(KIND)};
#undef KIND

int uidGridNativeType(int type)
{
    return type>=0 && type<UID_COLUMN_TYPES ? types[type].native : XUI_TABLE_CELL_TYPE_TEXT;
}

const char *uidGridTypeName(int type)
{
    return type>=0 && type<UID_COLUMN_TYPES ? types[type].name : types[UID_COLUMN_TEXT].name;
}

int uidGridDataGet(const uid_document *doc,uid_id id,uid_grid_data **out)
{
    uid_value value;
    *out=NULL;
    int result=uidGetProperty(doc,id,"data.properties",&value);
    return result ? result : uidGridDataRead(value.text,out);
}

void uidGridDataDestroy(uid_grid_data *data)
{
    if (!data) return;
    for (int i=0;i<data->property_count;++i) uidTableEditorRuleClear(&data->properties[i].editor);
    free(data);
}

uid_grid_layout uidGridLayout(const uid_document *doc,uid_id id,float zoom)
{
#define N(KEY,DEFAULT) uid_num(doc,id,KEY,DEFAULT)
#define C(FIELD,KEY,LABEL,STYLE,DEFAULT) .FIELD=(uint32_t)N(KEY,DEFAULT),
#define SCROLL(KEY,LABEL,STYLE,DEFAULT) (uint32_t)N(KEY,DEFAULT),
    uid_grid_layout layout={
        .name_width=(float)N("metrics.nameWidth",110)*zoom,.row_height=(float)N("metrics.rowHeight",24)*zoom,
        .category_height=(float)N("metrics.categoryHeight",24)*zoom,
        .description_height=(float)N("metrics.descriptionHeight",70)*zoom,
        .scroll=(float)fmin(N("value.scrollY",0)*zoom,XUI_LAYOUT_UNBOUNDED),
        .description=(int)N("behavior.descriptionMode",1),.edit_mode=(int)N("behavior.editMode",1),
        .scrollbar=(int)N("behavior.scrollbarMode",0),.selection=(int)N("data.selected",0),
        .colors={UID_GRID_COLORS(C)},.row_color=(uint32_t)N("appearance.rowColor",0xFFFFFFFFu),
        .text_color=(uint32_t)N("appearance.textColor",0x233246FFu),.scroll_colors={UID_GRID_SCROLL_COLORS(SCROLL)}
    };
#undef SCROLL
#undef C
#undef N
    /* Shared row/text colors supply the defaults for the more specific cell colors. */
    if (layout.row_color!=0xFFFFFFFFu) {
        if (layout.colors.iNameBackgroundColor==0xF7FAFEFFu) layout.colors.iNameBackgroundColor=layout.row_color;
        if (layout.colors.iValueBackgroundColor==0xFFFFFFFFu) layout.colors.iValueBackgroundColor=layout.row_color;
    }
    if (layout.text_color!=0x233246FFu) {
        if (layout.colors.iNameTextColor==0x233246FFu) layout.colors.iNameTextColor=layout.text_color;
        if (layout.colors.iValueTextColor==0x233246FFu) layout.colors.iValueTextColor=layout.text_color;
        if (layout.colors.iCategoryTextColor==0x233246FFu) layout.colors.iCategoryTextColor=layout.text_color;
    }
    return layout;
}

int uidGridCreate(xui_context context,xui_font font,xui_widget *out)
{
    const xui_property_grid_desc_t desc={.iSize=sizeof(desc),.pFont=font};
    return xuiPropertyGridCreate(context,out,&desc);
}

int uidGridEditorConfig(const uid_grid_property *property,xui_table_grid_editor_config_t *config,xui_combobox_item_t *options)
{
    const uid_table_editor_rule *rule=&property->editor;
    int type=uidGridNativeType(property->type);
    *config=(xui_table_grid_editor_config_t){.iPrecision=-1,.iEnumSelected=-1};
    int active=rule->numbers.present || rule->present || rule->choice_count || rule->palette_count ||
        rule->action || rule->filter || rule->format || rule->separator;
    if (!active) return 0;
    if (type==XUI_TABLE_CELL_TYPE_DATE || type==XUI_TABLE_CELL_TYPE_TIME || type==XUI_TABLE_CELL_TYPE_DATETIME) {
        config->bNullable=1;
        config->bShowSecond=1;
        config->sRangeSeparator=" - ";
    }
    uidTableEditorConfigureRule(rule,type,config,options);
    return 1;
}

#define TRY(call) do { int result_=(call); if (result_) return result_; } while (0)
int uidGridApply(xui_widget widget,const uid_grid_data *data,const uid_grid_layout *layout)
{
    TRY(xuiPropertyGridClear(widget));
    TRY(xuiPropertyGridSetMetrics(widget,layout->name_width,layout->row_height,layout->category_height));
    TRY(xuiPropertyGridSetDescriptionMode(widget,layout->description,layout->description_height));
    TRY(xuiPropertyGridSetEditMode(widget,layout->edit_mode));
    TRY(xuiPropertyGridSetScrollbarMode(widget,layout->scrollbar));
    TRY(xuiPropertyGridSetStyle(widget,&layout->colors));
#define STYLE(FIELD,KEY,LABEL,TOKEN,DEFAULT) {.iSize=sizeof(xui_style_property_t),.sName=TOKEN, \
    .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=layout->colors.FIELD}},
    const xui_style_property_t style[]={UID_GRID_COLORS(STYLE)};
#undef STYLE
    TRY(xuiWidgetSetInlineStyle(widget,style,sizeof(style)/sizeof(*style)));
    xui_widget table=xuiPropertyGridGetTableView(widget);
#define KEY(KEY,LABEL,TOKEN,DEFAULT) TOKEN,
    const char *const keys[]={UID_GRID_SCROLL_COLORS(KEY)};
#undef KEY
    xui_style_property_t scrollbar[6];
    for (int i=0;i<6;++i)
        scrollbar[i]=(xui_style_property_t){.iSize=sizeof(scrollbar[i]),.sName=keys[i],
            .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=layout->scroll_colors[i]}};
    const uint32_t *s=layout->scroll_colors;
    TRY(xuiTableViewSetScrollbarColors(table,s[0],s[1],s[2],s[3],s[4],s[5]));
    TRY(xuiWidgetSetInlineStyle(table,scrollbar,6));
    for (int i=0;i<data->category_count;++i) {
        const uid_grid_category *category=&data->categories[i];
        int result=xuiPropertyGridAddCategory(widget,category->id,category->name,category->expanded);
        if (result<0) return result;
    }
    for (int i=0;i<data->property_count;++i) {
        const uid_grid_property *p=&data->properties[i];
        const xui_property_desc_t desc={.sId=p->id,.sName=p->name,.sDescription=p->description,
            .sValue=p->value,.sDefaultValue=p->initial,.iType=uidGridNativeType(p->type),.iFlags=p->flags};
        int index=xuiPropertyGridAddProperty(widget,p->category,&desc);
        if (index<0) return index;
        xui_table_grid_editor_config_t config;
        xui_combobox_item_t items[UID_MAX_TABLE_EDITOR_ITEMS];
        if (uidGridEditorConfig(p,&config,items)) TRY(xuiPropertyGridSetEditorConfig(widget,index,&config));
    }
    int selected=layout->selection<data->property_count ? layout->selection : -1;
    TRY(xuiPropertyGridSetSelected(widget,selected));
    return XUI_OK;
}
#undef TRY
