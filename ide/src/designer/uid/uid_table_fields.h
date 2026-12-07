#ifndef UID_TABLE_FIELDS_H
#define UID_TABLE_FIELDS_H

#include "uidesign.h"
#include <string.h>

#define UID_TABLE_COLUMN_TYPES(FIELD) \
    FIELD(UID_COLUMN_TEXT, TEXT, "文字", "text") \
    FIELD(UID_COLUMN_NUMBER, FLOAT, "小数", "float") \
    FIELD(UID_COLUMN_CHECKBOX, BOOL, "复选框", "bool") \
    FIELD(UID_COLUMN_INTEGER, INT, "整数", "int") \
    FIELD(UID_COLUMN_MULTILINE, TEXTAREA, "多行文字", "textarea") \
    FIELD(UID_COLUMN_DATE, DATE, "日期", "date") \
    FIELD(UID_COLUMN_TIME, TIME, "时间", "time") \
    FIELD(UID_COLUMN_DATETIME, DATETIME, "日期和时间", "datetime") \
    FIELD(UID_COLUMN_ENUM, ENUM, "下拉选项", "enum") \
    FIELD(UID_COLUMN_COLOR, COLOR, "颜色", "color") \
    FIELD(UID_COLUMN_PICKER, PICKER, "选择器", "picker") \
    FIELD(UID_COLUMN_CUSTOM, CUSTOM, "自定义", "custom") \
    FIELD(UID_COLUMN_FILE, FILE, "文件", "file") \
    FIELD(UID_COLUMN_IMAGE, IMAGE, "图片", "image")

#define UID_TABLE_METRICS(FIELD) \
    FIELD("metrics.columnWidth", "默认列宽", "尺寸", 100, 1, 65536) \
    FIELD("metrics.rowHeight", "默认行高", "尺寸", 24, 1, 65536) \
    FIELD("metrics.headerHeight", "表头高度", "尺寸", 26, 1, 65536)

#define UID_TABLE_PLACEMENT(FIELD) \
    FIELD("data.selectedRow", "初始选中行", "选择", 0, -1, UID_MAX_TABLE_ROWS-1) \
    FIELD("data.selectedColumn", "初始选中列", "选择", -1, -1, UID_MAX_TABLE_COLUMNS-1) \
    FIELD("value.offsetX", "初始水平偏移", "视口", 0, 0, 65536) \
    FIELD("value.offsetY", "初始垂直偏移", "视口", 0, 0, 65536)

#define UID_TABLE_MODE(FIELD) \
    FIELD("behavior.selectionMode", "选择方式", 1, tableSelection) \
    FIELD("behavior.scrollbarMode", "滚动条样式", 0, tableScrollbar)

#define UID_TABLE_BODY_COLORS(FIELD) \
    FIELD(iBackgroundColor, "appearance.backgroundColor", "背景颜色", 0xFFFFFFFFu) \
    FIELD(iHeaderColor, "appearance.headerColor", "表头背景", 0xEEF5FCFFu) \
    FIELD(iHeaderTextColor, "appearance.headerTextColor", "表头文字", 0x233246FFu) \
    FIELD(iRowColor, "appearance.rowColor", "行背景", 0xFFFFFFFFu) \
    FIELD(iAltRowColor, "appearance.altRowColor", "交替行背景", 0xF9FCFFFFu) \
    FIELD(iHoverColor, "appearance.hoverColor", "悬停背景", 0xE7F3FDFFu) \
    FIELD(iSelectedColor, "appearance.selectedColor", "选中背景", 0xD8EAFEFFu) \
    FIELD(iDisabledColor, "appearance.disabledColor", "禁用背景", 0xEEF4FAFFu) \
    FIELD(iGridColor, "appearance.gridColor", "网格线", 0xD0DBE8FFu) \
    FIELD(iTextColor, "appearance.textColor", "文字颜色", 0x233246FFu) \
    FIELD(iDisabledTextColor, "appearance.disabledTextColor", "禁用文字", 0x8C9AAFFFu) \
    FIELD(iFocusRingColor, "appearance.focusColor", "焦点边框", 0x5B9BE8FFu)

#define UID_TABLE_SCROLL_COLORS(FIELD) \
    FIELD(iBarColor, "appearance.trackColor", "轨道颜色", 0xE4EBF3FFu) \
    FIELD(iThumbColor, "appearance.thumbColor", "滑块颜色", 0xAAB8C8FFu) \
    FIELD(iHoverColor, "appearance.scrollbarHoverColor", "滚动条悬停", 0x8EA6C0FFu) \
    FIELD(iActiveColor, "appearance.scrollbarActiveColor", "滚动条拖动", 0x6F89A6FFu) \
    FIELD(iFocusColor, "appearance.scrollbarFocusColor", "滚动条焦点", 0x5B9BE8FFu) \
    FIELD(iDisabledColor, "appearance.scrollbarDisabledColor", "滚动条禁用", 0xCED7E2FFu)

int uidTableHasStyle(const uid_document *, uid_id, int grid);

static inline int uidTableSelectionProperty(const char* key) {
    return !strcmp(key,"behavior.selectionMode") ||
           !strcmp(key,"data.selectedRow") || !strcmp(key,"data.selectedColumn");
}

#endif
