#ifndef UID_PROPERTY_GRID_H
#define UID_PROPERTY_GRID_H

#include "uid_table_edit_xui.h"
#include "xui.h"

#define UID_GRID_DEFAULT \
    "[{\"group\":\"general\",\"title\":\"General\"}," \
    "{\"group\":\"runtime\",\"title\":\"Runtime\",\"expanded\":false}," \
    "{\"group\":\"appearance\",\"title\":\"Appearance\"}," \
    "{\"category\":\"general\",\"id\":\"general.name\",\"name\":\"Name\",\"type\":0,\"value\":\"Button1\",\"default\":\"Button1\",\"description\":\"Control name\"}," \
    "{\"category\":\"general\",\"id\":\"general.enabled\",\"name\":\"Enabled\",\"type\":2,\"value\":\"true\",\"default\":\"true\",\"description\":\"Enabled state\"}," \
    "{\"category\":\"general\",\"id\":\"general.theme\",\"name\":\"Theme\",\"type\":8,\"value\":\"20\",\"default\":\"10\",\"description\":\"Theme selection\"," \
    "\"editor\":{\"choices\":[{\"text\":\"Light\",\"value\":10},{\"text\":\"Dark\",\"value\":20},{\"text\":\"Blue\",\"value\":30,\"enabled\":false}]," \
    "\"selected\":1,\"useValue\":true,\"selectedValue\":20}}," \
    "{\"category\":\"runtime\",\"id\":\"runtime.maxplayers\",\"name\":\"Max Players\",\"type\":3,\"value\":\"4\",\"default\":\"4\",\"description\":\"Integer property with range\"," \
    "\"editor\":{\"minimum\":1,\"maximum\":64,\"step\":1,\"precision\":0}}," \
    "{\"category\":\"appearance\",\"id\":\"appearance.background\",\"name\":\"Background\",\"type\":9,\"value\":\"#FFFFFF\",\"default\":\"#FFFFFF\",\"description\":\"Background color\",\"flags\":4," \
    "\"editor\":{\"alpha\":true,\"palette\":[4294967295,4160421631,3656056575,830396159]}}]"

#define UID_GRID_NUMBERS(F) \
    F("metrics.nameWidth","名称列宽","尺寸",110,0,65536) \
    F("metrics.rowHeight","属性行高","尺寸",24,0,65536) \
    F("metrics.categoryHeight","分类行高","尺寸",24,0,65536) \
    F("metrics.descriptionHeight","说明面板高度","尺寸",70,0,65536) \
    F("value.scrollY","初始垂直滚动","视口",0,0,XUI_LAYOUT_UNBOUNDED)

#define UID_GRID_COLORS(F) \
    F(iBackgroundColor,"appearance.backgroundColor","背景","propertygrid.background.color",0xFFFFFFFFu) \
    F(iGridColor,"appearance.gridColor","网格线","propertygrid.grid.color",0xD0DBE8FFu) \
    F(iCategoryBackgroundColor,"appearance.categoryColor","分类背景","propertygrid.category.background_color",0xEAF1F8FFu) \
    F(iCategoryHoverColor,"appearance.categoryHoverColor","分类悬停","propertygrid.category.hover_color",0xDDEAF7FFu) \
    F(iCategoryTextColor,"appearance.categoryTextColor","分类文字","propertygrid.category.text_color",0x233246FFu) \
    F(iCategoryIconColor,"appearance.categoryIconColor","分类图标","propertygrid.category.icon_color",0x52657AFFu) \
    F(iNameBackgroundColor,"appearance.nameBackgroundColor","名称背景","propertygrid.name.background_color",0xF7FAFEFFu) \
    F(iNameTextColor,"appearance.nameTextColor","名称文字","propertygrid.name.text_color",0x233246FFu) \
    F(iNameHoverColor,"appearance.nameHoverColor","名称悬停","propertygrid.name.hover_color",0xF0F6FDFFu) \
    F(iValueBackgroundColor,"appearance.valueBackgroundColor","值背景","propertygrid.value.background_color",0xFFFFFFFFu) \
    F(iValueTextColor,"appearance.valueTextColor","值文字","propertygrid.value.text_color",0x233246FFu) \
    F(iSelectedColor,"appearance.selectedColor","选中行","propertygrid.selected.color",0xD9EAFEFFu) \
    F(iReadonlyTextColor,"appearance.readonlyTextColor","只读文字","propertygrid.readonly.text_color",0x8C9AAFFFu) \
    F(iInvalidColor,"appearance.invalidColor","无效标记","propertygrid.invalid.color",0xD64856FFu) \
    F(iDirtyColor,"appearance.dirtyColor","修改标记","propertygrid.dirty.color",0x317ED6FFu)

#define UID_GRID_SCROLL_COLORS(F) \
    F("appearance.trackColor","滚动轨道","tableview.scrollbar.track_color",0xE4EBF3FFu) \
    F("appearance.thumbColor","滚动滑块","tableview.scrollbar.thumb_color",0xAAB8C8FFu) \
    F("appearance.scrollbarHoverColor","悬停滚动条","tableview.scrollbar.hover_color",0x8EA6C0FFu) \
    F("appearance.scrollbarActiveColor","按下滚动条","tableview.scrollbar.active_color",0x6F89A6FFu) \
    F("appearance.scrollbarFocusColor","滚动条焦点","tableview.scrollbar.focus_color",0x5B9BE8FFu) \
    F("appearance.scrollbarDisabledColor","禁用滚动条","tableview.scrollbar.disabled_color",0xCED7E2FFu)

typedef struct uid_grid_category {
    char id[XUI_PROPERTY_GRID_ID_CAPACITY],name[XUI_PROPERTY_GRID_NAME_CAPACITY];
    int expanded;
} uid_grid_category;

typedef struct uid_grid_property {
    char id[XUI_PROPERTY_GRID_ID_CAPACITY],name[XUI_PROPERTY_GRID_NAME_CAPACITY];
    char description[XUI_PROPERTY_GRID_DESCRIPTION_CAPACITY];
    char value[XUI_PROPERTY_GRID_VALUE_CAPACITY],initial[XUI_PROPERTY_GRID_VALUE_CAPACITY];
    int category,type,flags;
    uid_table_editor_rule editor;
} uid_grid_property;

typedef struct uid_grid_data {
    int category_count,property_count;
    uid_grid_category categories[XUI_PROPERTY_GRID_CATEGORY_CAPACITY];
    uid_grid_property properties[XUI_PROPERTY_GRID_PROPERTY_CAPACITY];
} uid_grid_data;

typedef struct uid_grid_layout {
    float name_width,row_height,category_height,description_height,scroll;
    int description,edit_mode,scrollbar,selection;
    xui_property_grid_style_t colors;
    uint32_t row_color,text_color,scroll_colors[6];
} uid_grid_layout;

int uidGridCategoryIndex(const uid_grid_data *data,const char *id);
int uidGridPropertyIndex(const uid_grid_data *data,const char *id);
int uidGridNativeType(int type);
const char *uidGridTypeName(int type);
int uidGridDataRead(const char *json,uid_grid_data **out);
int uidGridDataWrite(const uid_grid_data *data,char **out);
int uidGridDataGet(const uid_document *doc,uid_id id,uid_grid_data **out);
void uidGridDataDestroy(uid_grid_data *data);
uid_grid_layout uidGridLayout(const uid_document *doc,uid_id id,float zoom);
int uidGridCreate(xui_context context,xui_font font,xui_widget *out);
int uidGridApply(xui_widget widget,const uid_grid_data *data,const uid_grid_layout *layout);
int uidGridEditorConfig(const uid_grid_property *property,xui_table_grid_editor_config_t *config,xui_combobox_item_t *options);

#endif
