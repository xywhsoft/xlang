#include "uid_terminal.h"
#include "uid_internal.h"
#include <stdio.h>
#include <string.h>

const char *const uidTerminalKeys[]={"data.palette","data.selection","data.menuTitles"};
const char *const uidTerminalMenuKeys[]={"copy","paste","selectAll","clearScreen","clearScrollback","find"};
const uint32_t uidTerminalAnsi[]={
    0x000000FFu,0xCD3131FFu,0x0DBC79FFu,0xE5E510FFu,0x2472C8FFu,0xBC3FBCFFu,0x11A8CDFFu,0xE5E5E5FFu,
    0x666666FFu,0xF14C4CFFu,0x23D18BFFu,0xF5F543FFu,0x3B8EEAFFu,0xD670D6FFu,0x29B8DBFFu,0xFFFFFFFFu
};

int uidTerminalLoad(const uid_document *doc,uid_id id,uid_terminal_edit *data)
{
    memset(data,0,sizeof(*data));
    for (int part=0;part<UID_TERMINAL_PARTS;++part) {
        uid_value value;
        int result=uidGetProperty(doc,id,uidTerminalKeys[part],&value);
        if (!result) result=uidTerminalRead(value.text,part,data);
        if (result) return result;
    }
    return UID_OK;
}

int uidTerminalSetScrollPosition(xui_widget terminal,float x,float y)
{
#ifdef XUI_TERMINAL_HAS_SCROLL_POSITION
    return xuiTerminalSetScrollPosition(terminal,x,y);
#else
    (void)x;
    return xuiTerminalSetScrollOffset(terminal,y);
#endif
}

uid_terminal_style uidTerminalStyle(const uid_document *doc,uid_id id,float zoom)
{
#define COLOR(FIELD,KEY,LABEL,TOKEN,INITIAL) .FIELD=(uint32_t)uid_num(doc,id,KEY,INITIAL),
#define METRIC(FIELD,KEY,LABEL,INITIAL,MIN,MAX) .FIELD=(float)uid_num(doc,id,KEY,INITIAL),
#define FLAG(FIELD,KEY,LABEL) .FIELD=uid_num(doc,id,KEY,0)!=0,
    uid_terminal_style style={
        UID_TERMINAL_COLORS(COLOR) UID_TERMINAL_METRICS(METRIC) UID_TERMINAL_FLAGS(FLAG)
        .x=(float)uid_num(doc,id,"value.scrollX",0)*zoom,.y=(float)uid_num(doc,id,"value.scrollY",0)*zoom,
        .text=uid_text(doc,id,"data.text",UID_TERMINAL_TEXT),.pattern=uid_text(doc,id,"data.findText","")
    };
#undef FLAG
#undef METRIC
#undef COLOR
    style.width*=zoom;
    style.height*=zoom;
    style.padding*=zoom;
    return style;
}

int uidTerminalSelect(xui_widget terminal,const uid_terminal_edit *data)
{
    const int *p=data->points;
    return data->selected ? xuiTerminalSetSelectionRange(terminal,p[0],p[1],p[2],p[3])
                          : xuiTerminalClearSelection(terminal);
}

uint32_t uidTerminalDefaultColor(int index)
{
    if (index<16) return uidTerminalAnsi[index];
    if (index<232) {
        static const uint8_t levels[]={0,95,135,175,215,255};
        index-=16;
        return XUI_COLOR_RGBA(levels[index/36],levels[index/6%6],levels[index%6],255);
    }
    int gray=8+(index-232)*10;
    return XUI_COLOR_RGBA(gray,gray,gray,255);
}

#define TRY(CALL) do { int status=(CALL); if (status!=XUI_OK) return status; } while (0)
static int keep_terminal_grid(xui_widget widget,xui_rect_t viewport,void *user)
{
    (void)viewport;
    (void)user;
    /* The default layout callback fits the grid to the viewport. Designed grids have explicit dimensions. */
    return xuiTerminalResize(widget,xuiTerminalGetColumns(widget),xuiTerminalGetRows(widget));
}

static int keep_terminal_grid_on_bounds(xui_widget widget,const xui_event_t *event,void *user)
{
    (void)widget;
    (void)user;
    return event->iPhase==XUI_EVENT_PHASE_TARGET ? XUI_EVENT_DISPATCH_STOP : XUI_OK;
}

static xui_style_property_t terminal_style_color(const char *name,uint32_t color)
{
    return (xui_style_property_t){.iSize=sizeof(xui_style_property_t),.sName=name,
        .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=color}};
}

int uidTerminalApply(xui_widget terminal,const uid_terminal_style *style,const uid_terminal_edit *data)
{
    TRY(xuiWidgetSetLayoutCompleteCallback(terminal,keep_terminal_grid,NULL));
    TRY(xuiWidgetSetEventHandler(terminal,XUI_EVENT_BOUNDS_CHANGED,keep_terminal_grid_on_bounds,NULL));
    TRY(xuiTerminalSetColors(terminal,style->background,style->foreground,style->cursor,
        style->selection,style->selectionText,style->search,style->focus,style->link));
    TRY(xuiTerminalSetScrollbackLimit(terminal,(int)style->scrollback));
    TRY(xuiTerminalSetParseBudget(terminal,(int)style->budget));
    TRY(xuiTerminalSetMetrics(terminal,style->width,style->height,style->padding));
    TRY(xuiTerminalResize(terminal,(int)style->columns,(int)style->rows));
    TRY(xuiTerminalSetNewlineMode(terminal,XUI_TERMINAL_NEWLINE_TEXT));
    TRY(xuiTerminalClear(terminal));
    TRY(xuiTerminalClearScrollback(terminal));
    xui_style_property_t properties[24];
    char paletteKeys[16][32];
    int size=0;
#define COLOR(FIELD,KEY,LABEL,TOKEN,INITIAL) properties[size++]=terminal_style_color(TOKEN,style->FIELD);
    UID_TERMINAL_COLORS(COLOR)
#undef COLOR
    for (int i=0;i<16;++i) {
        snprintf(paletteKeys[i],sizeof(paletteKeys[i]),"terminal.palette.%d",i);
        properties[size++]=terminal_style_color(paletteKeys[i],data->custom[i] ? data->colors[i] : uidTerminalAnsi[i]);
    }
    TRY(xuiWidgetSetInlineStyle(terminal,properties,size));
    for (int i=16;i<UID_TERMINAL_COLORS_COUNT;++i)
        if (data->custom[i]) TRY(xuiTerminalSetPalette(terminal,i,data->colors[i]));
    int count=xuiTerminalWriteText(terminal,style->text);
    if (count<0) return count;
    TRY(xuiTerminalFlush(terminal));
    TRY(xuiTerminalSetBracketedPaste(terminal,style->bracketed));
    TRY(xuiTerminalSetLigaturesEnabled(terminal,style->ligatures));
    for (int i=0;i<UID_TERMINAL_COMMANDS;++i) TRY(xuiTerminalSetMenuTitle(terminal,i+1,data->titles[i]));
    TRY(uidTerminalSelect(terminal,data));
    uint32_t flags=style->caseSensitive ? XUI_TERMINAL_SEARCH_CASE_SENSITIVE : 0;
    if (!*style->pattern) (void)xuiTerminalClearFind(terminal);
    else if (style->backward) (void)xuiTerminalFindPrev(terminal,style->pattern,flags,NULL,NULL);
    else (void)xuiTerminalFindText(terminal,style->pattern,flags,NULL,NULL);
    if (style->useScroll) TRY(uidTerminalSetScrollPosition(terminal,style->x,style->y));
    return XUI_OK;
}
#undef TRY
