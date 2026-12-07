#ifndef UID_NAVIGATION_H
#define UID_NAVIGATION_H

#include "uidesign.h"
#include "xui.h"

#define UID_PAGE_METRICS(F) \
    F("metrics.itemHeight","按钮高度","page.item.height",28,1,4096) \
    F("metrics.pageWidth","页码宽度","page.width.page",28,1,4096) \
    F("metrics.textWidth","文字宽度","page.width.text",42,1,4096) \
    F("metrics.navWidth","导航按钮宽度","page.width.nav",36,1,4096) \
    F("metrics.ellipsisWidth","省略按钮宽度","page.width.ellipsis",24,1,4096)
#define UID_PAGE_COLORS(F) \
    F("appearance.backgroundColor","背景","page.background.color",0xFFFFFFFFu) \
    F("appearance.borderColor","边框","page.border.color",0x9EB6D1FFu) \
    F("appearance.textColor","文字","page.text.color",0x233246FFu) \
    F("appearance.hoverColor","悬停背景","page.hover.color",0xEAF3FFFFu) \
    F("appearance.activeColor","按下背景","page.active.color",0xD9EAFEFFu) \
    F("appearance.currentColor","当前页背景","page.current.color",0x317ED6FFu) \
    F("appearance.currentTextColor","当前页文字","page.current_text.color",0xFFFFFFFFu) \
    F("appearance.disabledTextColor","禁用文字","page.disabled_text.color",0x8C9AAFFFu)
#define UID_CAROUSEL_METRICS(F) \
    F("metrics.arrowSize","箭头尺寸","carousel.arrow.size",32,0,4096) \
    F("metrics.indicatorSize","指示点尺寸","carousel.indicator.size",8,0,4096) \
    F("metrics.indicatorGap","指示点间距","carousel.indicator.gap",8,0,4096) \
    F("metrics.indicatorBottom","底部间距","carousel.indicator.bottom",12,0,4096)
#define UID_CAROUSEL_COLORS(F) \
    F("appearance.backgroundColor","背景","carousel.background.color",0xF7FAFEFFu) \
    F("appearance.arrowColor","箭头背景","carousel.arrow.color",0x5A6D82AAu) \
    F("appearance.arrowHoverColor","箭头悬停","carousel.arrow.hover_color",0x34475DCCu) \
    F("appearance.arrowTextColor","箭头","carousel.arrow.text_color",0xFFFFFFFFu) \
    F("appearance.indicatorColor","普通指示点","carousel.indicator.color",0xAAB8C8FFu) \
    F("appearance.indicatorActiveColor","当前指示点","carousel.indicator.active_color",0x317ED6FFu) \
    F("appearance.indicatorHoverColor","悬停指示点","carousel.indicator.hover_color",0x6DA4E8FFu)
#define UID_BREADCRUMB_TEXT_COLORS(F) \
    F("appearance.textColor","文字","breadcrumb.text.color",0x233246FFu) \
    F("appearance.hoverTextColor","悬停文字","breadcrumb.text.hover_color",0x317ED6FFu) \
    F("appearance.activeTextColor","按下文字","breadcrumb.text.active_color",0x1F5FA8FFu) \
    F("appearance.disabledTextColor","禁用文字","breadcrumb.text.disabled_color",0x8C9AAFFFu)
#define UID_BREADCRUMB_COLORS(F) \
    UID_BREADCRUMB_TEXT_COLORS(F) \
    F("appearance.separatorColor","分隔符颜色","breadcrumb.separator.color",0x6B7F95FFu) \
    F("appearance.backgroundColor","背景","breadcrumb.background.color",0)
#define UID_BREADCRUMB_METRICS(F) \
    F("metrics.gap","项目间距","breadcrumb.gap",6,0,4096) \
    F("metrics.paddingX","水平留白","breadcrumb.padding_x",8,0,4096) \
    F("metrics.paddingY","垂直留白","breadcrumb.padding_y",4,0,4096)
#define UID_NAV_FOCUS(F,P) F("appearance.focusColor","焦点",P ".focus.color",0x5B9BE8FFu)

#define UID_CAROUSEL_PAGES "[{\"id\":1,\"title\":\"页面 1\"},{\"id\":2,\"title\":\"页面 2\"},{\"id\":3,\"title\":\"页面 3\"}]"
#define UID_BREADCRUMB_ITEMS "[{\"text\":\"Home\",\"clickable\":true,\"value\":1},{\"text\":\"Project\",\"clickable\":true,\"value\":2},{\"text\":\"Editor\",\"clickable\":false,\"value\":3}]"

enum { UID_NAV_PAGE=1, UID_NAV_CAROUSEL, UID_NAV_BREADCRUMB };
typedef struct uid_breadcrumb_items {
    int count;
    xui_breadcrumb_item_t items[XUI_BREADCRUMB_MAX_ITEMS];
} uid_breadcrumb_items;

int uidNavigationKind(const char *type);
int uidNavigationCreate(xui_context context,xui_font font,int kind,xui_widget *out);
int uidNavigationStyle(xui_widget widget,const uid_document *document,uid_id id,int kind,float zoom,int design);
int uidPageHit(xui_widget widget,float x,float y);
int uidCarouselIndicatorAt(xui_widget widget,float x,float y,xui_rect_t *indicator);
int uidCarouselHit(xui_widget widget,float x,float y,int arrows);
int uidBreadcrumbHit(xui_widget widget,float x,float y,int *separator);
int uidBreadcrumbItemsGet(const uid_document *document,uid_id id,uid_breadcrumb_items *items);
int uidBreadcrumbItemsRead(const char *json,uid_breadcrumb_items *items);
int uidBreadcrumbItemsWrite(const uid_breadcrumb_items *items,char **out);
void uidBreadcrumbItemsClear(uid_breadcrumb_items *items);

#endif
