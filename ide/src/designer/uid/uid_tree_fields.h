#ifndef UID_TREE_FIELDS_H
#define UID_TREE_FIELDS_H

#define UID_TREE_METRICS(F) \
    F("metrics.itemHeight", "节点行高", 23, 1, 1024) \
    F("metrics.indent", "每级缩进", 18, 0, 1024) \
    F("metrics.padding", "行内边距", 8, 0, 1024) \
    F("metrics.borderWidth", "边框宽度", 1, 0, 128)

#define UID_TREE_BODY_COLORS(F) \
    F(Background, "appearance.backgroundColor", "背景", 0xFFFFFFFFu) \
    F(Border, "appearance.borderColor", "边框", 0x9EB6D1FFu) \
    F(Focus, "appearance.focusColor", "焦点", 0x5B9BE8FFu) \
    F(Row, "appearance.rowColor", "节点背景", 0xFFFFFFFFu) \
    F(Hover, "appearance.hoverColor", "鼠标悬停", 0xEAF3FFFFu) \
    F(Selected, "appearance.selectedColor", "选中节点背景", 0x317ED6FFu) \
    F(Text, "appearance.textColor", "节点文字", 0x233246FFu) \
    F(DisabledText, "appearance.disabledTextColor", "禁用文字", 0x8C9AAFFFu)

#define UID_TREE_DECORATION_COLORS(F) \
    F(Expander, "appearance.expanderColor", "展开箭头", 0x52657AFFu) \
    F(Icon, "appearance.iconColor", "节点图标", 0x7A8EA5FFu) \
    F(Check, "appearance.checkColor", "复选框", 0x317ED6FFu)

#endif
