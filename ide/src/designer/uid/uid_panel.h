#ifndef UID_PANEL_H
#define UID_PANEL_H

#include "uidesign.h"
#include <xui.h>

#define UID_PANEL_CHROME_COLORS(F) \
    F(BackgroundColor,"appearance.backgroundColor","外部背景颜色","panel.background.color",0xF7FBFFFFu,0xF8FCFFFFu) \
    F(HeaderColor,"appearance.headerColor","标题栏背景颜色","panel.header.color",0xEAF2FBFFu,0xE8F3FBFFu) \
    F(ClientColor,"appearance.clientColor","内容区背景颜色","panel.client.color",0xFFFFFFFFu,0xF8FCFFFFu)
#define UID_PANEL_COLORS(F) \
    F(DisabledTitleColor,"appearance.disabledTitleColor","禁用标题颜色","text.disabled_color",0x8C9AAFFFu,0x808D9EFFu) \
    UID_PANEL_CHROME_COLORS(F)
#define UID_PANEL_METRICS(F) \
    F(HeaderHeight,"metrics.headerHeight","标题栏高度","panel.header.height",28,28) \
    F(HeaderGap,"metrics.headerGap","标题栏与内容区间距","panel.header.gap",0,6) \
    F(IconSize,"metrics.iconSize","标题图标尺寸","panel.icon.size",16,16)

#define UID_PANEL_TITLE_FLAGS (XUI_TEXT_ALIGN_LEFT|XUI_TEXT_ALIGN_MIDDLE|XUI_TEXT_CLIP)
#define UID_PANEL_INLINE_LIMIT 9

const uid_property_desc *uidPanelProperties(int *count);
int uidPanelLegacyDefault(const char *key,uid_value *out);
int uidPanelApply(xui_widget panel,const uid_document *doc,uid_id id,float zoom);
int uidPanelInlineStyles(const uid_document *doc,uid_id id,float zoom,xui_style_property_t *out);
int uidPanelTitlePreview(xui_widget panel,const uid_document *doc,uid_id id);

#endif
