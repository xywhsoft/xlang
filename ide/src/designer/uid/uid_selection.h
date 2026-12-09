#ifndef UID_SELECTION_H
#define UID_SELECTION_H

#include "uidesign.h"
#include "xui.h"

enum { UID_SELECTION_RADIO=1, UID_SELECTION_TOGGLE, UID_SELECTION_CARD, UID_SELECTION_GROUP, UID_SELECTION_CHECKBOX };
#define UID_RADIO_OPTIONS_LIMIT 32
#define UID_RADIO_NATIVE_SIZE 18
#define UID_TOGGLE_NATIVE_WIDTH 38
#define UID_TOGGLE_NATIVE_HEIGHT 22
#define UID_TOGGLE_NATIVE_THUMB 14
#define UID_RADIO_OPTIONS \
    "[{\"text\":\"Option A\",\"id\":1,\"enabled\":true},{\"text\":\"Option B\",\"id\":2,\"enabled\":true}," \
    "{\"text\":\"Option C\",\"id\":3,\"enabled\":false}]"

#define UID_INDICATOR_RECTS(F) \
    F("unchecked.x","未选中 X",0) F("unchecked.y","未选中 Y",0) \
    F("unchecked.w","未选中宽度",0) F("unchecked.h","未选中高度",0) \
    F("checked.x","已选中 X",0) F("checked.y","已选中 Y",0) \
    F("checked.w","已选中宽度",0) F("checked.h","已选中高度",0)
#define UID_SELECTION_TEXT_COLORS(F) \
    F("appearance.textColor","文字颜色",0x233246FFu) \
    F("appearance.disabledTextColor","禁用文字",0x8C9AAFFFu)
#define UID_RADIO_COLORS(F) \
    F("appearance.accentColor","选中颜色",0x317ED6FFu) \
    F("appearance.borderColor","边框颜色",0x8DA5C0FFu) \
    F("appearance.hoverBorderColor","悬停边框",0x317ED6FFu) \
    F("appearance.focusColor","焦点边框",0x5B9BE8FFu)
#define UID_TOGGLE_COLORS(F) \
    F("appearance.accentColor","选中颜色",0x317ED6FFu) \
    F("appearance.trackColor","轨道背景",0xD5DEE8FFu) \
    F("appearance.hoverTrackColor","轨道悬停背景",0xC7D7EAFFu) \
    F("appearance.focusColor","焦点边框",0x5B9BE8FFu)
#define UID_TOGGLE_INNER(F) \
    F("appearance.uncheckedTextColor","未选中文字",0x52657AFFu) \
    F("appearance.checkedTextColor","已选中文字",0xFFFFFFFFu)
#define UID_TOGGLE_METRICS(F) \
    F("metrics.trackWidth","轨道宽度",44) F("metrics.trackHeight","轨道高度",22) \
    F("metrics.thumbSize","滑块尺寸",18) F("metrics.gap","指示器与标签间距",8) \
    F("metrics.innerTextPadding","状态文字内边距",6) F("metrics.innerTextGap","滑块与状态文字间距",2)
#define UID_CARD_MINIMUM(F) \
    F("metrics.minWidth","最小宽度",96) F("metrics.minHeight","最小高度",56)
#define UID_CARD_PADDING(F) \
    F("metrics.paddingLeft","左内边距",16) F("metrics.paddingTop","上内边距",14) \
    F("metrics.paddingRight","右内边距",16) F("metrics.paddingBottom","下内边距",14)
#define UID_CARD_METRICS(F) \
    F("metrics.borderWidth","边框宽度",1) F("metrics.checkedBorderWidth","已选中边框宽度",2) \
    F("metrics.cornerSize","角标尺寸",18) F("metrics.focusWidth","焦点线宽",2)
#define UID_CARD_COLORS(F) \
    F("appearance.backgroundColor","背景",0xFFFFFFFFu) \
    F("appearance.hoverBackgroundColor","悬停背景",0xF0F6FDFFu) \
    F("appearance.activeBackgroundColor","按下背景",0xE2F0FFFFu) \
    F("appearance.checkedBackgroundColor","已选中背景",0xF4F9FFFFu) \
    F("appearance.borderColor","边框",0x9EB6D1FFu) \
    F("appearance.hoverBorderColor","悬停边框",0x317ED6FFu) \
    F("appearance.checkedBorderColor","已选中边框",0x317ED6FFu) \
    F("appearance.cornerColor","角标背景",0x317ED6FFu) \
    F("appearance.checkColor","勾选符号",0xFFFFFFFFu)
#define UID_CARD_STATE_COLORS(F) \
    F("appearance.disabledBorderColor","禁用边框",0xD6DBE1A0u) \
    F("appearance.focusColor","焦点边框",0x5B9BE8FFu)

int uidSelectionKind(const char *type);
const uid_property_desc *uidCheckboxProperties(int *count);
int uidCheckboxLegacyDefault(const char *key,uid_value *out);
int uidCheckboxColorsAuthored(const uid_document *doc,uid_id id);
int uidSelectionHasChildren(const uid_document *doc,uid_id group);
int uidSelectionAuthoredIndex(const uid_document *doc,uid_id group);
int uidSelectionMember(const char *type);
int uidSelectionCreate(xui_context context,xui_font font,int kind,xui_widget *out);
int uidSelectionApply(xui_widget widget,const uid_document *doc,uid_id id,int kind,float zoom);
int uidSelectionSetImage(xui_widget widget,int kind,xui_surface surface,const xui_rect_t crops[2]);
void uidSelectionReadCrops(const uid_document *doc,uid_id id,xui_rect_t crops[2]);
int uidSelectionOptionsGet(const uid_document *doc,uid_id id,uid_list_rows *rows);
int uidSelectionOptionsIndex(const uid_document *doc,uid_id id,const uid_list_rows *rows);
int uidSelectionAddOptions(xui_widget group,xui_font font,const uid_document *doc,uid_id id,float zoom,xui_surface image);
int uidSelectionSelectMember(xui_widget group,int index);
xui_widget uidSelectionNextMember(xui_widget group,xui_widget previous);

#endif
