#ifndef UID_TERMINAL_H
#define UID_TERMINAL_H

#include "uidesign.h"
#include "xui.h"

#define UID_TERMINAL_TEXT "$ xui_uidesign\nready"
#define UID_TERMINAL_COLORS(F) \
    F(background,"appearance.backgroundColor","背景","terminal.background.color",0x101820FFu) \
    F(foreground,"appearance.foregroundColor","文字","terminal.foreground.color",0xD7E4F2FFu) \
    F(cursor,"appearance.cursorColor","光标","terminal.cursor.color",0xFFFFFFFFu) \
    F(selection,"appearance.selectionColor","选区背景","terminal.selection.color",0x317ED680u) \
    F(selectionText,"appearance.selectionTextColor","选中文字","terminal.selection.text_color",0xFFFFFFFFu) \
    F(search,"appearance.searchHighlightColor","查找高亮","terminal.search.highlight_color",0xFFC5426Eu) \
    F(focus,"appearance.focusColor","焦点","terminal.focus.color",0x5B9BE8FFu) \
    F(link,"appearance.linkHoverColor","链接悬停","terminal.link.hover_color",0x569CD6FFu)

#define UID_TERMINAL_METRICS(F) \
    F(columns,"metrics.columns","列数",80,1,1000) \
    F(rows,"metrics.rows","行数",24,1,1000) \
    F(scrollback,"metrics.scrollback","回滚历史行数",1000,1,1000000) \
    F(budget,"metrics.parseBudget","每次解析字节数",4096,1,16777216) \
    F(width,"metrics.cellWidth","字符单元宽度（0 为自动）",0,0,8192) \
    F(height,"metrics.cellHeight","字符单元高度（0 为自动）",0,0,8192) \
    F(padding,"metrics.padding","内边距",8,0,8192)

#define UID_TERMINAL_FLAGS(F) \
    F(bracketed,"behavior.bracketedPaste","带边界的粘贴") \
    F(ligatures,"behavior.ligaturesEnabled","使用字体连字") \
    F(caseSensitive,"behavior.findCaseSensitive","区分大小写") \
    F(backward,"behavior.findBackward","从末尾开始查找") \
    F(useScroll,"behavior.useScroll","使用初始滚动位置")

enum { UID_TERMINAL_PALETTE, UID_TERMINAL_SELECTION, UID_TERMINAL_MENU, UID_TERMINAL_PARTS };
enum { UID_TERMINAL_COLORS_COUNT=256, UID_TERMINAL_COMMANDS=6, UID_TERMINAL_COORD_LIMIT=1000001 };

typedef struct uid_terminal_edit {
    unsigned char custom[UID_TERMINAL_COLORS_COUNT];
    uint32_t colors[UID_TERMINAL_COLORS_COUNT];
    int selected;
    int points[4];
    char titles[UID_TERMINAL_COMMANDS][UID_MAX_TEXT+1];
} uid_terminal_edit;

typedef struct uid_terminal_style {
#define COLOR(FIELD,KEY,LABEL,TOKEN,INITIAL) uint32_t FIELD;
    UID_TERMINAL_COLORS(COLOR)
#undef COLOR
#define METRIC(FIELD,KEY,LABEL,INITIAL,MIN,MAX) float FIELD;
    UID_TERMINAL_METRICS(METRIC)
#undef METRIC
#define FLAG(FIELD,KEY,LABEL) int FIELD;
    UID_TERMINAL_FLAGS(FLAG)
#undef FLAG
    float x,y;
    const char *text,*pattern;
} uid_terminal_style;

extern const char *const uidTerminalKeys[UID_TERMINAL_PARTS];
extern const char *const uidTerminalMenuKeys[UID_TERMINAL_COMMANDS];
extern const uint32_t uidTerminalAnsi[16];
int uidTerminalRead(const char *json,int part,uid_terminal_edit *data);
int uidTerminalWrite(const uid_terminal_edit *data,int part,char **out);
int uidTerminalLoad(const uid_document *doc,uid_id id,uid_terminal_edit *data);
int uidTerminalSetScrollPosition(xui_widget terminal,float x,float y);
uid_terminal_style uidTerminalStyle(const uid_document *doc,uid_id id,float zoom);
int uidTerminalApply(xui_widget terminal,const uid_terminal_style *style,const uid_terminal_edit *data);
int uidTerminalSelect(xui_widget terminal,const uid_terminal_edit *data);
uint32_t uidTerminalDefaultColor(int index);

#endif
