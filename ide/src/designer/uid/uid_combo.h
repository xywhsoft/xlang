#ifndef UID_COMBO_H
#define UID_COMBO_H

#include "uid_picker.h"

#define UID_COMBO_ITEMS \
    "[{\"text\":\"Item 1\",\"value\":1},{\"text\":\"Item 2\",\"value\":2},{\"text\":\"Item 3\",\"value\":3,\"enabled\":false}]"
#define UID_COMBO_BUTTONS(F) \
    F("appearance.buttonColor","按钮背景","combobox.button.color",0xECF6FDFFu) \
    F("appearance.buttonHoverColor","按钮悬停","combobox.button.hover_color",0xDCEFFBFFu) \
    F("appearance.buttonOpenColor","按钮展开","combobox.button.open_color",0xCFE5F7FFu)
#define UID_COMBO_POPUP(F) \
    F("appearance.popupPanelColor","弹层背景","combobox.popup.panel_color",0xFAFDFFFFu) \
    F("appearance.popupBorderColor","弹层边框","combobox.popup.border_color",0x7AA4CAFFu) \
    F("appearance.popupShadowColor","弹层阴影","combobox.popup.shadow_color",0x2C46602Eu) \
    F("appearance.popupHoverColor","弹层悬停背景","combobox.popup.hover_color",0x367DBEFFu) \
    F("appearance.popupTextColor","弹层文字","combobox.popup.text_color",0x1C3C5EFFu) \
    F("appearance.popupHoverTextColor","弹层悬停文字","combobox.popup.hover_text_color",0xFFFFFFFFu) \
    F("appearance.popupDisabledTextColor","弹层禁用文字","combobox.popup.disabled_text_color",0x8E98A6D2u) \
    F("appearance.popupSeparatorColor","弹层分隔线","combobox.popup.separator_color",0xCADAE8FFu)
#define UID_COMBO_COLORS(F) \
    UID_PICKER_COLORS(F,"combobox") UID_PICKER_BORDER(F,"combobox") \
    UID_PICKER_ARROWS(F,"combobox",0x34475DFFu,0x9AA8BAFFu) UID_COMBO_BUTTONS(F) UID_COMBO_POPUP(F)

typedef struct uid_combo_items {
    int count;
    xui_combobox_item_t items[XUI_COMBOBOX_ITEM_CAPACITY];
} uid_combo_items;

void uidComboItemsClear(uid_combo_items *items);
int uidComboItemsRead(const char *json,uid_combo_items *items);
int uidComboItemsWrite(const uid_combo_items *items,char **out);
int uidComboItemsGet(const uid_document *document,uid_id id,uid_combo_items *items);
int uidComboInitial(const uid_document *document,uid_id id,const uid_combo_items *items);
int uidComboSelectable(const uid_combo_items *items,int index);
int uidComboIndexForValue(const uid_combo_items *items,int value);
int uidComboCreate(xui_context context,xui_font font,xui_widget *out);
int uidComboStyle(xui_widget widget,const uid_document *document,uid_id id,float zoom,int design);
int uidComboApply(xui_widget widget,const uid_document *document,uid_id id);
int uidComboOpenPreview(xui_widget widget);
float uidComboRowHeight(const uid_document *document,uid_id id,float zoom);

#endif
