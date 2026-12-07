#ifndef UID_CASCADER_H
#define UID_CASCADER_H

#include "uid_picker.h"

#define UID_CASCADER_DEFAULT_ITEMS \
    "[{\"id\":1,\"text\":\"UI\",\"value\":1},{\"id\":2,\"parent\":1,\"text\":\"Controls\",\"value\":2}," \
    "{\"id\":3,\"parent\":2,\"text\":\"Button\",\"value\":3,\"leaf\":true}," \
    "{\"id\":4,\"parent\":2,\"text\":\"Input\",\"value\":4,\"leaf\":true}]"
#define UID_CASCADER_PLACEHOLDER(F) \
    F("appearance.placeholderColor","占位文字","cascader.placeholder.color",0x8C9AAFFFu)
#define UID_CASCADER_BUTTONS(F) \
    F("appearance.buttonColor","按钮背景","cascader.button.color",0xF6FAFDFFu) \
    F("appearance.buttonHoverColor","按钮悬停","cascader.button.hover_color",0xE6F6EEFFu) \
    F("appearance.buttonOpenColor","按钮展开","cascader.button.open_color",0xDCF2E8FFu)
#define UID_CASCADER_POPUP(F) \
    F("appearance.popupPanelColor","弹层背景","cascader.popup.panel_color",0xFFFFFFFFu) \
    F("appearance.popupBorderColor","弹层边框","cascader.popup.border_color",0x9EB6D1FFu) \
    F("appearance.popupShadowColor","弹层阴影","cascader.popup.shadow_color",0x0000002Eu) \
    F("appearance.popupTextColor","弹层文字","cascader.popup.text_color",0x233246FFu) \
    F("appearance.popupMutedTextColor","弹层次要文字","cascader.popup.muted_text_color",0x6B7F95FFu) \
    F("appearance.popupHoverColor","弹层悬停背景","cascader.popup.hover_color",0xF0F6FDFFu) \
    F("appearance.popupActiveColor","当前路径背景","cascader.popup.active_color",0xE7F1FCFFu) \
    F("appearance.popupSelectedColor","已选路径背景","cascader.popup.selected_color",0xEEF6FFFFu) \
    F("appearance.popupActiveTextColor","当前路径文字","cascader.popup.active_text_color",0x1F5FA8FFu) \
    F("appearance.popupDisabledTextColor","弹层禁用文字","cascader.popup.disabled_text_color",0x8C9AAFFFu) \
    F("appearance.popupSeparatorColor","弹层分隔线","cascader.popup.separator_color",0xD0DBE8FFu)
#define UID_CASCADER_COLORS(F) \
    UID_CASCADER_PLACEHOLDER(F) UID_PICKER_COLORS(F,"cascader") UID_PICKER_BORDER(F,"cascader") \
    UID_PICKER_ARROWS(F,"cascader",0x8C9AAFFFu,0x8C9AAFFFu) UID_CASCADER_BUTTONS(F) UID_CASCADER_POPUP(F)

typedef struct uid_cascader_metrics {
    float itemHeight, borderWidth, columnWidth, popupHeight, popupMaxHeight;
} uid_cascader_metrics;

uid_cascader_metrics uidCascaderMetrics(const uid_document *document,uid_id id,float zoom);
int uidCascaderItemsValid(const uid_tree_items *tree);
int uidCascaderItemsRead(const char *json,uid_tree_items *tree);
int uidCascaderItemsGet(const uid_document *document,uid_id id,uid_tree_items *tree);
int uidCascaderItemsWrite(const uid_tree_items *tree,char **out);
int uidCascaderPath(const uid_tree_items *tree,int id,int anyLevel,int values[XUI_CASCADER_PATH_CAPACITY]);
int uidCascaderStyle(xui_widget widget,const uid_document *document,uid_id id,float zoom,int design);
int uidCascaderPopulate(xui_widget widget,const uid_tree_items *tree,int selected);
int uidCascaderApply(xui_widget widget,const uid_document *document,uid_id id);
int uidCascaderOpenPreview(xui_widget widget);

#endif
