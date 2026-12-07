#ifndef UID_HYPERLINK_FIELDS_H
#define UID_HYPERLINK_FIELDS_H

#define UID_HYPERLINK_COLORS(FIELD) \
    FIELD(iTextColor, TextColor, "appearance.textColor", "文字颜色", 0x1C66B0FFu) \
    FIELD(iHoverTextColor, HoverTextColor, "appearance.hoverTextColor", "悬停文字颜色", 0x2484D6FFu) \
    FIELD(iActiveTextColor, ActiveTextColor, "appearance.activeTextColor", "按下文字颜色", 0x1668B0FFu) \
    FIELD(iDisabledTextColor, DisabledTextColor, "appearance.disabledTextColor", "禁用文字颜色", 0x8C9AAFFFu)

#define UID_HYPERLINK_FLAGS(FIELD) \
    FIELD(iTextFlags, TextFlags, "text.flags", "文字对齐", 272, textAlignChoices) \
    FIELD(iWrapMode, WrapMode, "text.wrapMode", "换行方式", 0, textWrapChoices)

#define UID_HYPERLINK_UNDERLINES(FIELD) \
    FIELD(bUnderline, "text.underline", "常态下划线") \
    FIELD(bHoverUnderline, "text.hoverUnderline", "悬停下划线") \
    FIELD(bActiveUnderline, "text.activeUnderline", "按下下划线")

#define UID_HYPERLINK_SPACING(FIELD) \
    FIELD(fLineGap, LineGap, "text.lineGap", "行距") \
    FIELD(fParagraphGap, ParagraphGap, "text.paragraphGap", "段落间距")

#endif
