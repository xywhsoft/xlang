#include "uid_navigation.h"
#include "uid_internal.h"
#include <limits.h>
#include <math.h>
#include <string.h>

int uidNavigationKind(const char *type)
{
    if (!strcmp(type,"xui.page")) return UID_NAV_PAGE;
    if (!strcmp(type,"xui.carousel")) return UID_NAV_CAROUSEL;
    if (!strcmp(type,"xui.breadcrumb")) return UID_NAV_BREADCRUMB;
    return 0;
}

int uidNavigationCreate(xui_context context,xui_font font,int kind,xui_widget *out)
{
    if (kind==UID_NAV_PAGE) {
        xui_page_desc_t desc={.iSize=sizeof(desc),.pFont=font};
        return xuiPageCreate(context,out,&desc);
    }
    if (kind==UID_NAV_CAROUSEL) {
        xui_carousel_desc_t desc={.iSize=sizeof(desc),.pFont=font};
        return xuiCarouselCreate(context,out,&desc);
    }
    xui_breadcrumb_desc_t desc={.iSize=sizeof(desc),.pFont=font};
    return xuiBreadcrumbCreate(context,out,&desc);
}

#define APPLY(call) do { int result_=(call); if (result_!=XUI_OK) return result_; } while (0)
#define N(KEY,DF) uid_num(document,id,KEY,DF)
#define T(KEY,DF) uid_text(document,id,KEY,DF)
#define C(KEY,LABEL,STYLE,DF) (uint32_t)N(KEY,DF),
#define M(KEY,LABEL,STYLE,DF,MIN,MAX) (float)N(KEY,DF)*zoom,

static int page_style(xui_widget widget,const uid_document *document,uid_id id,float zoom)
{
    if (N("behavior.useTotal",0))
        APPLY(xuiPageSetTotal(widget,(int)N("data.totalCount",120),(int)N("data.pageSize",10)));
    else APPLY(xuiPageSetPageCount(widget,(int)N("data.pageCount",12)));
    APPLY(xuiPageSetCurrent(widget,(int)N("data.current",1),0));
    APPLY(xuiPageSetWindowSize(widget,(int)N("data.windowSize",5)));
    APPLY(xuiPageSetText(widget,T("text.first","<<"),T("text.last",">>"),T("text.prev","<"),T("text.next",">")));
    const float metrics[]={UID_PAGE_METRICS(M)};
    const uint32_t colors[]={UID_PAGE_COLORS(C)};
    APPLY(xuiPageSetMetrics(widget,metrics[0],metrics[1],metrics[2],metrics[3],metrics[4]));
    APPLY(xuiPageSetColors(widget,colors[0],colors[1],colors[2],colors[3],colors[4],colors[5],colors[6],colors[7]));
    return xuiPageSetFocusColor(widget,(uint32_t)N("appearance.focusColor",0x5B9BE8FFu));
}

static int carousel_style(xui_widget widget,const uid_document *document,uid_id id,float zoom,int design)
{
    uid_sections pages;
    int result=uidSectionsGet(document,id,UID_SECTION_CAROUSEL,&pages);
    if (result) return result;
    int current=(int)fmin(pages.count-1,N("data.current",0));
    result=xuiCarouselSetPageCount(widget,pages.count);
    for (int i=0;!result && i<pages.count;++i) {
        xui_widget page=xuiCarouselGetPageWidget(widget,i);
        xuiWidgetSetUserData(page,(void*)(intptr_t)pages.items[i].id);
        result=xuiWidgetSetLayoutType(page,XUI_LAYOUT_MANUAL);
    }
    uidSectionsClear(&pages);
    if (result) return result;
    APPLY(xuiCarouselSetCurrent(widget,current,0));
    APPLY(xuiCarouselSetLoop(widget,N("behavior.loop",1)!=0));
    APPLY(xuiCarouselSetAutoPlay(widget,!design && N("behavior.autoPlay",0)!=0,(float)N("behavior.autoInterval",3)));
    APPLY(xuiCarouselSetIndicatorsVisible(widget,N("behavior.showIndicators",1)!=0));
    APPLY(xuiCarouselSetArrowsOnHover(widget,!design && N("behavior.arrowsOnHover",1)!=0));
    const float metrics[]={UID_CAROUSEL_METRICS(M)};
    const uint32_t colors[]={UID_CAROUSEL_COLORS(C)};
    APPLY(xuiCarouselSetMetrics(widget,metrics[0],metrics[1],metrics[2],metrics[3]));
    APPLY(xuiCarouselSetColors(widget,colors[0],colors[1],colors[2],colors[3],colors[4],colors[5],colors[6]));
    return xuiCarouselSetFocusColor(widget,(uint32_t)N("appearance.focusColor",0x5B9BE8FFu));
}

static int breadcrumb_style(xui_widget widget,const uid_document *document,uid_id id,float zoom)
{
    uid_breadcrumb_items items;
    int result=uidBreadcrumbItemsGet(document,id,&items);
    if (result) return result;
    result=xuiBreadcrumbSetItems(widget,items.items,items.count);
    uidBreadcrumbItemsClear(&items);
    if (result) return result;
    APPLY(xuiBreadcrumbSetSeparator(widget,T("text.separator","/")));
    const float metrics[]={UID_BREADCRUMB_METRICS(M)};
    const uint32_t colors[]={UID_BREADCRUMB_TEXT_COLORS(C)};
    APPLY(xuiBreadcrumbSetMetrics(widget,metrics[0],metrics[1],metrics[2]));
    APPLY(xuiBreadcrumbSetTextColors(widget,colors[0],colors[1],colors[2],colors[3]));
    APPLY(xuiBreadcrumbSetSeparatorColor(widget,(uint32_t)N("appearance.separatorColor",0x6B7F95FFu)));
    return xuiBreadcrumbSetBackgroundColor(widget,(uint32_t)N("appearance.backgroundColor",0));
}
#undef C
#undef M

static int inline_style(xui_widget widget,const uid_document *document,uid_id id,int kind,float zoom)
{
#define STYLE(NAME,TYPE,FIELD,VALUE) {.iSize=sizeof(xui_style_property_t),.sName=NAME, \
    .tValue={.iSize=sizeof(xui_style_value_t),.iType=TYPE,.FIELD=VALUE}},
#define COLOR(KEY,LABEL,NAME,DEFAULT) STYLE(NAME,XUI_STYLE_VALUE_COLOR,iColor,(uint32_t)N(KEY,DEFAULT))
#define METRIC(KEY,LABEL,NAME,DEFAULT,MIN,MAX) STYLE(NAME,XUI_STYLE_VALUE_FLOAT,fFloat,(float)N(KEY,DEFAULT)*zoom)
    if (kind==UID_NAV_PAGE) {
        const xui_style_property_t props[]={UID_PAGE_COLORS(COLOR) UID_NAV_FOCUS(COLOR,"page") UID_PAGE_METRICS(METRIC)};
        return xuiWidgetSetInlineStyle(widget,props,sizeof(props)/sizeof(*props));
    }
    if (kind==UID_NAV_CAROUSEL) {
        const xui_style_property_t props[]={UID_CAROUSEL_COLORS(COLOR) UID_NAV_FOCUS(COLOR,"carousel") UID_CAROUSEL_METRICS(METRIC)
            STYLE("carousel.arrow.hover_only",XUI_STYLE_VALUE_BOOL,iInt,0)
            STYLE("carousel.indicator.visible",XUI_STYLE_VALUE_BOOL,iInt,N("behavior.showIndicators",1)!=0)};
        return xuiWidgetSetInlineStyle(widget,props,sizeof(props)/sizeof(*props));
    }
    const xui_style_property_t props[]={UID_BREADCRUMB_COLORS(COLOR) UID_BREADCRUMB_METRICS(METRIC)
        METRIC("metrics.separatorIconSize","","breadcrumb.separator.icon_size",12,0,4096)};
    return xuiWidgetSetInlineStyle(widget,props,sizeof(props)/sizeof(*props));
#undef METRIC
#undef COLOR
#undef STYLE
}

int uidNavigationStyle(xui_widget widget,const uid_document *document,uid_id id,int kind,float zoom,int design)
{
    int result=kind==UID_NAV_PAGE ? page_style(widget,document,id,zoom) :
        kind==UID_NAV_CAROUSEL ? carousel_style(widget,document,id,zoom,design) : breadcrumb_style(widget,document,id,zoom);
    return !result && design ? inline_style(widget,document,id,kind,zoom) : result;
}
#undef APPLY
#undef T
#undef N

static int inside(xui_rect_t rect,float x,float y)
{
    return rect.fW>0 && rect.fH>0 && x>=rect.fX && y>=rect.fY && x<rect.fX+rect.fW && y<rect.fY+rect.fH;
}

int uidBreadcrumbHit(xui_widget widget,float x,float y,int *separator)
{
    if (separator) *separator=0;
    if (!widget || !inside(xuiWidgetGetContentRect(widget),x,y)) return -1;
    int count=xuiBreadcrumbGetItemCount(widget);
    for (int i=0;i<count;++i) {
        if (inside(xuiBreadcrumbGetItemRect(widget,i),x,y)) return i;
        if (separator && i+1<count && inside(xuiBreadcrumbGetSeparatorRect(widget,i),x,y)) {
            *separator=1;
            return i;
        }
    }
    return -1;
}

int uidPageHit(xui_widget widget,float x,float y)
{
    int current=xuiPageGetCurrent(widget), count=xuiPageGetPageCount(widget);
    for (int i=0;i<xuiPageGetItemCount(widget);++i) {
        xui_page_item_info_t entry={.iSize=sizeof(entry)};
        if (xuiPageGetItemInfo(widget,i,&entry)!=XUI_OK || !entry.bEnabled || !inside(entry.tRect,x,y)) continue;
        switch (entry.iType) {
        case XUI_PAGE_ITEM_FIRST: return 1;
        case XUI_PAGE_ITEM_LAST: return count;
        case XUI_PAGE_ITEM_PREV: return current>1 ? current-1 : 1;
        case XUI_PAGE_ITEM_NEXT: return current<count ? current+1 : count;
        case XUI_PAGE_ITEM_PAGE: return entry.iPage;
        default: return current;
        }
    }
    return -1;
}

int uidCarouselIndicatorAt(xui_widget widget,float x,float y,xui_rect_t *indicator)
{
    xui_rect_t world=xuiWidgetGetWorldRect(widget);
    if (!inside((xui_rect_t){0,0,world.fW,world.fH},x,y)) return -1;
    int nearest=-1;
    float distance=0;
    int count=xuiWidgetGetAccessibleNodeCount(widget);
    for (int i=1;i<count;++i) {
        xui_accessible_node_t node={.iSize=sizeof(node)};
        if (xuiWidgetGetAccessibleNode(widget,i,&node)!=XUI_OK || node.iRole!=XUI_ACCESSIBLE_ROLE_TAB ||
            node.tBounds.fW<=0 || node.tBounds.fH<=0) continue;
        xui_rect_t rect=node.tBounds;
        rect.fX-=world.fX;
        rect.fY-=world.fY;
        float dx=x-(rect.fX+rect.fW/2.0f),dy=y-(rect.fY+rect.fH/2.0f);
        float halfWidth=fmaxf(rect.fW,16)/2.0f,halfHeight=fmaxf(rect.fH,16)/2.0f;
        if (dx< -halfWidth || dx>=halfWidth || dy< -halfHeight || dy>=halfHeight) continue;
        float square=dx*dx+dy*dy;
        if (nearest>=0 && square>=distance) continue;
        nearest=node.iColumn;
        distance=square;
        if (indicator) *indicator=rect;
    }
    return nearest;
}

int uidCarouselHit(xui_widget widget,float x,float y,int arrows)
{
    int indicator=uidCarouselIndicatorAt(widget,x,y,NULL);
    if (indicator>=0 || !arrows) return indicator;
    float arrow;
    if (xuiCarouselGetMetrics(widget,&arrow,NULL,NULL,NULL)!=XUI_OK) return -1;
    xui_rect_t content=xuiWidgetGetContentRect(widget);
    int count=xuiCarouselGetPageCount(widget), current=xuiCarouselGetCurrent(widget);
    if (count<2) return -1;
    arrow=fmaxf(16,arrow);
    float top=content.fY+(content.fH-arrow)/2;
    if (inside((xui_rect_t){content.fX+18,top,arrow,arrow},x,y))
        return current>0 ? current-1 : xuiCarouselGetLoop(widget) ? count-1 : -1;
    if (inside((xui_rect_t){content.fX+content.fW-arrow-18,top,arrow,arrow},x,y))
        return current+1<count ? current+1 : xuiCarouselGetLoop(widget) ? 0 : -1;
    return -1;
}
