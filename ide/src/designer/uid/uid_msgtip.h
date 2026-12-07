#ifndef UID_MSGTIP_FIELDS_H
#define UID_MSGTIP_FIELDS_H
#include "uidesign.h"

#define UID_MSGTIP_TEXT "Saved successfully."
#define UID_MSGTIP_DURATION 2.4
#define UID_MSGTIP_METRICS(F) \
    F(fMinWidth,"metrics.minWidth","最小宽度","尺寸",92,32,8192) \
    F(fMaxWidth,"metrics.maxWidth","最大宽度","尺寸",360,32,8192) \
    F(fMinHeight,"metrics.minHeight","最小高度","尺寸",40,24,8192) \
    F(fPaddingX,"metrics.paddingX","水平内边距","尺寸",16,0,4096) \
    F(fPaddingY,"metrics.paddingY","垂直内边距","尺寸",10,0,4096) \
    F(fIconSize,"metrics.iconSize","图标尺寸","尺寸",20,0,4096) \
    F(fIconGap,"metrics.iconGap","图标间距","尺寸",8,0,4096) \
    F(fOffsetY,"metrics.offsetY","屏幕垂直偏移","位置",-72,-8192,8192)
#define UID_MSGTIP_COLORS(F) \
    F(iBackgroundColor,"appearance.backgroundColor","背景","msgtip.background.color",0x202A36DEu) \
    F(iBorderColor,"appearance.borderColor","边框","msgtip.border.color",0x7297BE78u) \
    F(iTextColor,"appearance.textColor","文字","msgtip.text.color",0xFFFFFFFFu) \
    F(iIconColor,"appearance.iconColor","图标着色","msgtip.icon.color",0x4E9FDCFFu) \
    F(iShadowColor,"appearance.shadowColor","阴影","msgtip.shadow.color",0x00000000u)

#endif
