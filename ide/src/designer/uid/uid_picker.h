#ifndef UID_PICKER_H
#define UID_PICKER_H

#include "uidesign.h"
#include "xui.h"

#define UID_PICKER_COLORS(F,P) \
    F("appearance.textColor","文字",P ".text.color",0x233246FFu) \
    F("appearance.disabledTextColor","禁用文字",P ".text.disabled_color",0x8C9AAFFFu) \
    F("appearance.backgroundColor","背景",P ".background.color",0xFFFFFFFFu) \
    F("appearance.hoverBackgroundColor","悬停背景",P ".background.hover_color",0xF0F6FDFFu) \
    F("appearance.openBackgroundColor","展开背景",P ".background.open_color",0xE7F1FCFFu) \
    F("appearance.disabledBackgroundColor","禁用背景",P ".background.disabled_color",0xEEF2F7FFu)
#define UID_PICKER_BORDER(F,P) \
    F("appearance.borderColor","边框",P ".border.color",0x9EB6D1FFu) \
    F("appearance.hoverBorderColor","悬停边框",P ".border.hover_color",0x7EA4CFFFu) \
    F("appearance.focusBorderColor","焦点边框",P ".border.focus_color",0x317ED6FFu)
#define UID_PICKER_ARROWS(F,P,C,D) \
    F("appearance.arrowColor","箭头",P ".arrow.color",C) \
    F("appearance.disabledArrowColor","禁用箭头",P ".arrow.disabled_color",D)
#define UID_PICKER_POPUP_COLORS(F,P) \
    F("appearance.popupPanelColor","弹层背景",P ".popup.panel_color",0xFFFFFFFFu) \
    F("appearance.popupBorderColor","弹层边框",P ".popup.border_color",0x9EB6D1FFu) \
    F("appearance.popupShadowColor","弹层阴影",P ".popup.shadow_color",0x0000002Eu) \
    F("appearance.popupTextColor","弹层文字",P ".popup.text_color",0x233246FFu) \
    F("appearance.popupMutedTextColor","弹层次要文字",P ".popup.muted_text_color",0x6B7F95FFu) \
    F("appearance.popupAccentColor","弹层强调色",P ".accent.color",0x317ED6FFu) \
    F("appearance.popupFieldColor","弹层输入框",P ".field.color",0xFFFFFFFFu) \
    F("appearance.popupFieldBorderColor","弹层输入框边框",P ".field.border_color",0x9EB6D1FFu)
#define UID_PICKER_SEPARATOR(F,P) F("appearance.popupSeparatorColor","弹层分隔线",P ".separator.color",0xD0DBE8FFu)
#define UID_COLOR_BUTTONS(F) \
    F("appearance.buttonColor","按钮背景","colorpicker.button.color",0xECF6FDFFu) \
    F("appearance.buttonHoverColor","按钮悬停","colorpicker.button.hover_color",0xDCEEFFFFu) \
    F("appearance.buttonOpenColor","按钮展开","colorpicker.button.open_color",0xCFE5F7FFu)
#define UID_COLOR_PALETTE "[830396159,3595065087,765292287]"
#define UID_COLOR_DEFAULT 0x317ED6FFu

typedef struct uid_color_palette {
    int count;
    uint32_t colors[XUI_COLOR_PICKER_PALETTE_CAPACITY];
} uid_color_palette;

int uidColorPickerHex(const char *text,uint32_t *out);
int uidColorPaletteRead(const char *json,uid_color_palette *palette);
int uidColorPaletteWrite(const uid_color_palette *palette,char **out);
int uidColorPaletteGet(const uid_document *document,uid_id id,uid_color_palette *palette);
int uidColorPickerCreate(xui_context context,xui_font font,xui_widget *out);
int uidColorPickerStyle(xui_widget widget,const uid_document *document,uid_id id,float zoom,int design);
int uidColorPickerOpenPreview(xui_widget widget);


#define UID_DATE_POPUP_STATUS(F) \
    F("appearance.popupSelectedTextColor","选中日期文字","datepicker.day.selected_text_color",0xFFFFFFFFu) \
    F("appearance.popupDisabledDayColor","禁用日期","datepicker.day.disabled_color",0xB7C3D0FFu)

#define UID_DATE_VALUE "2026-01-01"
#define UID_DATE_RANGE_END "2026-01-02"
#define UID_DATE_MINIMUM "2020-01-01"
#define UID_DATE_MAXIMUM "2030-12-31"

typedef struct uid_date_picker_state {
    int mode, nullable, hasValue, hasMin, hasMax;
    int64_t value, start, end, minimum, maximum, span;
} uid_date_picker_state;

int uidDatePickerCreate(xui_context context,xui_font font,xui_widget *out);
int uidDatePickerReadState(const uid_document *document,uid_id id,uid_date_picker_state *state);
int uidDatePickerStyle(xui_widget widget,const uid_document *document,uid_id id,float zoom,int design);
int uidDatePickerIsRange(int mode);
int uidDatePickerOpenPreview(xui_widget widget);
void uidPickerPopupSize(const uid_document *document,uid_id id,const uid_date_picker_state *date,float zoom,float *width,float *height);

#endif
