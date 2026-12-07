#ifndef UID_LIST_FIELDS_H
#define UID_LIST_FIELDS_H
#include "uidesign.h"

#define UID_LIST_METRICS(F) \
    F("metrics.itemHeight", "行高", "listview.item.height", 24, 1, 1024) \
    F("metrics.padding", "行内边距", "listview.padding", 8, 0, 512) \
    F("metrics.borderWidth", "边框宽度", "listview.border.width", 1, 0, 128)

#define UID_LIST_COLORS(F) \
    F("appearance.backgroundColor", "背景", "listview.background.color", 0xFFFFFFFFu) \
    F("appearance.borderColor", "边框", "listview.border.color", 0x9EB6D1FFu) \
    F("appearance.focusColor", "焦点边框", "listview.focus.color", 0x5B9BE8FFu) \
    F("appearance.rowColor", "列表项背景", "listview.row.color", 0xFFFFFFFFu) \
    F("appearance.hoverColor", "悬停背景", "listview.row.hover_color", 0xEAF3FFFFu) \
    F("appearance.selectedColor", "选中背景", "listview.row.selected_color", 0x317ED6FFu) \
    F("appearance.textColor", "文字", "listview.text.color", 0x233246FFu) \
    F("appearance.disabledTextColor", "禁用文字", "listview.text.disabled_color", 0x8C9AAFFFu)

#define UID_LIST_SCROLL_COLORS(F) \
    F("appearance.trackColor", "滚动条轨道", "listview.scrollbar.track_color", 0xE4EBF3FFu) \
    F("appearance.thumbColor", "滚动条滑块", "listview.scrollbar.thumb_color", 0xAAB8C8FFu) \
    F("appearance.scrollbarHoverColor", "滚动条悬停", "listview.scrollbar.hover_color", 0x8EA6C0FFu) \
    F("appearance.scrollbarActiveColor", "滚动条拖动", "listview.scrollbar.active_color", 0x6F89A6FFu) \
    F("appearance.scrollbarFocusColor", "滚动条焦点", "listview.scrollbar.focus_color", 0x5B9BE8FFu) \
    F("appearance.scrollbarDisabledColor", "滚动条禁用", "listview.scrollbar.disabled_color", 0xCED7E2FFu)

enum { UID_LIST_SIZE=1, UID_LIST_PALETTE=2, UID_LIST_SCROLL_PALETTE=4 };
unsigned uidListStyleGroups(const uid_document *, uid_id);

#endif
