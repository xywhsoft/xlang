#ifndef UID_BAR_MODEL_H
#define UID_BAR_MODEL_H

#include "uidesign.h"
#include "xui.h"

enum { UID_BAR_NONE, UID_BAR_TOOLBAR, UID_BAR_STATUS };
#define UID_BAR_LIMIT XUI_TOOLBAR_ITEM_CAPACITY

#define UID_TOOLBAR_METRICS(F) \
    F(fItemWidth,"metrics.itemWidth","条目宽度","item.width",64,1) \
    F(fItemHeight,"metrics.itemHeight","条目高度","item.height",30,1) \
    F(fSeparatorSize,"metrics.separatorSize","分隔线尺寸","separator.size",8,1) \
    F(fGroupGap,"metrics.groupGap","组间距","group_gap",8,0) \
    F(fOverflowSize,"metrics.overflowButtonSize","溢出按钮尺寸","overflow.size",28,1) \
    F(fPaddingX,"metrics.paddingX","水平内边距","padding.x",6,0) \
    F(fPaddingY,"metrics.paddingY","垂直内边距","padding.y",4,0) \
    F(fBorderWidth,"metrics.borderWidth","边框宽度","border.width",1,0) \
    F(fIconSize,"metrics.iconSize","图标大小","icon.size",16,0) \
    F(fIconGap,"metrics.iconGap","图标文字间距","icon.gap",6,0)
#define UID_STATUSBAR_METRICS(F) \
    F(fHeight,"metrics.height","状态栏高度","height",24,1) \
    F(fPaddingX,"metrics.paddingX","水平内边距","padding.x",8,0) \
    F(fPaddingY,"metrics.paddingY","垂直内边距","padding.y",2,0) \
    F(fGap,"metrics.gap","条目间距","gap",8,0) \
    F(fItemPaddingX,"metrics.itemPaddingX","条目水平内边距","item.padding.x",6,0) \
    F(fItemPaddingY,"metrics.itemPaddingY","条目垂直内边距","item.padding.y",2,0) \
    F(fProgressHeight,"metrics.progressHeight","进度条高度","progress.height",6,1) \
    F(fBorderWidth,"metrics.borderWidth","边框宽度","border.width",1,0) \
    F(fTopBorderWidth,"metrics.topBorderWidth","顶部边线宽度","top_border.width",1,0)
#define UID_BAR_COMMON_COLORS(F) \
    F(iBackgroundColor,"appearance.backgroundColor","背景","background.color",0xF7FAFEFFu) \
    F(iBorderColor,"appearance.borderColor","边框","border.color",0x9EB6D1FFu) \
    F(iHoverColor,"appearance.hoverColor","悬停","item.hover_color",0xEAF3FFFFu) \
    F(iActiveColor,"appearance.activeColor","按下","item.active_color",0xD9EAFEFFu) \
    F(iFocusColor,"appearance.focusColor","焦点轮廓","focus.color",0x5B9BE8FFu) \
    F(iTextColor,"appearance.textColor","文字","text.color",0x233246FFu) \
    F(iDisabledTextColor,"appearance.disabledTextColor","禁用文字","text.disabled_color",0x8C9AAFFFu)
#define UID_TOOLBAR_COLORS(F) \
    UID_BAR_COMMON_COLORS(F) \
    F(iItemColor,"appearance.itemColor","条目背景","item.color",0xFFFFFFFFu) \
    F(iCheckedColor,"appearance.checkedColor","选中背景","item.checked_color",0xBCD7F5FFu) \
    F(iDisabledColor,"appearance.disabledColor","禁用背景","item.disabled_color",0xEEF2F7FFu) \
    F(iSeparatorColor,"appearance.separatorColor","分隔线","separator.color",0xD0DBE8FFu) \
    F(iIconColor,"appearance.iconColor","默认图标颜色","icon.color",0x34475DFFu)
#define UID_STATUSBAR_COLORS(F) \
    UID_BAR_COMMON_COLORS(F) \
    F(iItemColor,"appearance.itemColor","条目背景","item.color",0x00000000u) \
    F(iHighlightColor,"appearance.highlightColor","强调颜色","highlight.color",0x317ED6FFu) \
    F(iProgressTrackColor,"appearance.progressTrackColor","进度轨道","progress.track_color",0xE4EBF3FFu) \
    F(iProgressFillColor,"appearance.progressFillColor","进度填充","progress.fill_color",0x317ED6FFu)

#define UID_TOOLBAR_INITIAL_ITEMS \
    "[{\"text\":\"New\",\"tooltip\":\"Create new file\",\"value\":1},{\"text\":\"Open\",\"tooltip\":\"Open file\",\"value\":2}," \
    "{\"type\":2,\"enabled\":false,\"value\":0},{\"text\":\"Run\",\"type\":1,\"checked\":true,\"tooltip\":\"Run selected task\",\"group\":1,\"value\":3}]"
#define UID_STATUSBAR_INITIAL_ITEMS \
    "[{\"text\":\"Ready\",\"width\":96,\"value\":1},{\"type\":2,\"section\":1,\"flex\":1,\"value\":2}," \
    "{\"text\":\"100%\",\"type\":1,\"section\":2,\"width\":120,\"progress\":1,\"value\":3}]"

typedef struct uid_bar_item {
    int type, enabled, flag, value, group, section;
    char *text, *tooltip, *icon;
    double x,y,w,h;
    double width,flex,minimum,maximum,progress;
} uid_bar_item;

typedef struct uid_bar_items {
    int count;
    uid_bar_item items[UID_BAR_LIMIT];
} uid_bar_items;

int uidBarKind(const char *type);
int uidBarLimit(int kind);
void uidBarItemInit(uid_bar_item *item, int kind, int type, int value);
void uidBarItemClear(uid_bar_item *item);
void uidBarItemsClear(uid_bar_items *items);
int uidBarItemsRead(const char *json, int kind, uid_bar_items *out);
int uidBarItemsWrite(const uid_bar_items *items, int kind, char **out);
int uidBarVisualItemAt(xui_widget widget, int kind, float x, float y);
typedef char *(*uid_bar_asset_path)(const char *source, void *user);
int uidBarPopulate(xui_widget widget, const uid_document *document, uid_id node, int kind, const uid_bar_items *items,
                   float zoom, int design, xui_surface *icons, uid_bar_asset_path resolve, void *user);
void uidBarReleaseIcons(xui_context context, xui_surface *icons);

#endif
