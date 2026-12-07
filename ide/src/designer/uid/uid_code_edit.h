#ifndef UID_CODE_EDIT_H
#define UID_CODE_EDIT_H

#include "uidesign.h"
#include "xui.h"

#define UID_CODE_INITIAL "int main(void) {\n    return 0;\n}"
#define UID_CODE_MARKER_ROWS "[{\"line\":1,\"kind\":1,\"tooltip\":\"Breakpoint\"},{\"line\":2,\"kind\":4,\"tooltip\":\"Bookmark\"}]"
#define UID_CODE_INDICATOR_ROWS "[{\"id\":1,\"style\":1,\"start\":15,\"end\":21},{\"id\":2,\"style\":7,\"start\":4,\"end\":8}]"
#define UID_CODE_DIAGNOSTIC_ROWS "[{\"severity\":2,\"start\":15,\"end\":21,\"code\":\"sample.return\",\"message\":\"Sample diagnostic\",\"source\":\"UIDesign\"}]"
#define UID_CODE_SELECTION_ROWS "[{\"anchor\":4,\"caret\":8}]"
#define UID_CODE_FOLD_ROWS "[{\"startLine\":1,\"endLine\":3}]"
#define UID_CODE_STYLE_ROWS "[{\"style\":1,\"foreground\":526362879,\"bold\":true},{\"style\":7,\"foreground\":1803523583,\"italic\":true},{\"style\":14,\"foreground\":590497535,\"background\":4292905727}]"
#define UID_CODE_TOKEN_ROWS "[{\"token\":0,\"style\":0},{\"token\":1,\"style\":1},{\"token\":2,\"style\":2},{\"token\":3,\"style\":3},{\"token\":4,\"style\":4},{\"token\":5,\"style\":5},{\"token\":6,\"style\":6},{\"token\":7,\"style\":7},{\"token\":8,\"style\":8},{\"token\":9,\"style\":9},{\"token\":10,\"style\":10},{\"token\":11,\"style\":11}]"

#define UID_CODE_BOOL_FIELDS(F) \
    F(read_only,"behavior.readonly","只读",0) \
    F(wrap,"behavior.wordWrap","自动换行",0) \
    F(whitespace,"behavior.showWhitespace","显示空白",0) \
    F(show_eol,"behavior.showEol","显示换行符",0) \
    F(guides,"behavior.indentGuides","缩进参考线",1) \
    F(expand_tabs,"behavior.expandTabs","使用空格缩进",1) \
    F(numbers,"behavior.lineNumbers","显示行号",1) \
    F(markers,"behavior.markerMargin","显示标记栏",1) \
    F(folds,"behavior.foldMargin","显示折叠栏",1) \
    F(diagnostics,"behavior.diagnosticMargin","显示诊断栏",1) \
    F(changes,"behavior.changeMargin","显示修改栏",1)

#define UID_CODE_NUMBER_FIELDS(F) \
    F(padding,"metrics.lineNumberPadding","行号内边距","尺寸",2,0,64) \
    F(tab_columns,"metrics.tabColumns","制表符宽度","尺寸",4,1,32) \
    F(indent_columns,"metrics.indentColumns","缩进宽度","尺寸",4,1,32) \
    F(scroll_x,"value.scrollX","水平滚动位置","视口",0,0,XUI_LAYOUT_UNBOUNDED) \
    F(scroll_y,"value.scrollY","垂直滚动位置","视口",0,0,XUI_LAYOUT_UNBOUNDED)

#define UID_CODE_FIND_NUMBERS(F) \
    F(start,"find.startOffset","查找起点","查找",0,0,INT32_MAX) \
    F(range_start,"find.rangeStart","范围起点","查找",0,0,INT32_MAX) \
    F(range_end,"find.rangeEnd","范围终点","查找",0,0,INT32_MAX)

#define UID_CODE_COLORS(F) \
    F("theme.backgroundColor","背景",0xFFFFFFFFu) \
    F("theme.textColor","正文",0x233246FFu) \
    F("theme.keywordColor","关键字",0x1F5FA8FFu) \
    F("theme.typeColor","类型",0x8A4CB8FFu) \
    F("theme.identifierColor","标识符",0x233246FFu) \
    F("theme.numberColor","数字",0xB45F06FFu) \
    F("theme.stringColor","字符串",0x2F7D32FFu) \
    F("theme.charColor","字符",0x2F7D32FFu) \
    F("theme.commentColor","注释",0x6B7F95FFu) \
    F("theme.preprocessorColor","预处理指令",0x9C4D7BFFu) \
    F("theme.operatorColor","运算符",0x34475DFFu) \
    F("theme.braceColor","括号",0x34475DFFu) \
    F("theme.errorColor","错误文本",0xB42318FFu) \
    F("theme.selectionTextColor","选区文字",0x12365CFFu) \
    F("theme.selectionColor","选区背景",0xD7E8FFFFu) \
    F("theme.currentLineColor","当前行背景",0xF3F8FFFFu) \
    F("theme.searchTextColor","匹配文字",0x233246FFu) \
    F("theme.searchColor","匹配背景",0xFFE08AFFu) \
    F("theme.matchedBraceColor","匹配括号文字",0x0F5132FFu) \
    F("theme.matchedBraceBackground","匹配括号背景",0xD1F2DDFFu) \
    F("theme.marginColor","边栏背景",0xF0F4F8FFu) \
    F("theme.lineNumberColor","行号",0x6B7F95FFu) \
    F("theme.foldIconColor","折叠图标",0x52657AFFu) \
    F("theme.markerColor","标记",0x317ED6FFu) \
    F("theme.diagnosticErrorColor","错误诊断",0xD64856FFu) \
    F("theme.diagnosticWarningColor","警告诊断",0xD68910FFu) \
    F("theme.diagnosticInfoColor","信息诊断",0x317ED6FFu)

enum uid_code_part {
    UID_CODE_TEXT, UID_CODE_FIND, UID_CODE_MARKERS, UID_CODE_INDICATORS,
    UID_CODE_DIAGNOSTICS, UID_CODE_MARGINS, UID_CODE_SELECTIONS, UID_CODE_FOLDS,
    UID_CODE_MENUS, UID_CODE_STYLES, UID_CODE_TOKENS, UID_CODE_PART_COUNT
};
enum uid_code_field_kind {
    UID_CODE_INT, UID_CODE_FLOAT, UID_CODE_STRING, UID_CODE_COLOR,
    UID_CODE_BOOL, UID_CODE_ENUM, UID_CODE_FLAGS
};

#define UID_CODE_MAX_FIELDS 7
#define UID_CODE_ROW_LIMIT 256

typedef struct uid_code_option {
    const char *key,*label;
    int value;
} uid_code_option;

typedef struct uid_code_field {
    const char *key,*label;
    enum uid_code_field_kind kind;
    double initial,min,max;
    const uid_code_option *options;
    int option_count;
} uid_code_field;

typedef struct uid_code_part_desc {
    const char *key,*label;
    const uid_code_field *fields;
    int count;
} uid_code_part_desc;

typedef struct uid_code_cell {
    double number;
    char *text;
} uid_code_cell;

typedef struct uid_code_row {
    uid_code_cell cells[UID_CODE_MAX_FIELDS];
} uid_code_row;

typedef struct uid_code_rows {
    uid_code_row *items;
    int count,capacity;
} uid_code_rows;

typedef struct uid_code_settings {
    const char *text,*language;
    int eol,sizing,align,find_mode,find_window;
#define FIELD(NAME,KEY,LABEL,DEFAULT) int NAME;
    UID_CODE_BOOL_FIELDS(FIELD)
#undef FIELD
    int tab_columns,indent_columns;
    float padding,scroll_x,scroll_y;
    uint32_t display;
    xui_find_options_t find;
} uid_code_settings;

extern const uid_code_part_desc uidCodeParts[UID_CODE_PART_COUNT];
int uidCodePart(const char *key);
int uidCodeRowsAppend(uid_code_rows *rows,int part);
void uidCodeRowsRemove(uid_code_rows *rows,int part,int index);
void uidCodeRowsClear(uid_code_rows *rows,int part);
int uidCodeRowsRead(const char *json,int part,uid_code_rows *rows);
int uidCodeRowsWrite(const uid_code_rows *rows,int part,char **out);
int uidCodeReadPart(const uid_document *doc,uid_id id,int part,uid_code_rows *rows);
int uidCodeFieldFromLegacy(const uid_code_field *field,const char *text,uid_code_cell *value);
uid_code_settings uidCodeSettings(const uid_document *doc,uid_id id,float zoom);
void uidCodeBaseStyles(const uid_document *doc,uid_id id,xui_code_style_t styles[XUI_CODE_STYLE_COUNT]);
xui_code_style_t uidCodeStyleRow(const uid_code_row *row);
int uidCodeOffset(const char *text,int offset);
int uidCodeLineCount(const char *text);
int uidCodeConfigure(xui_widget widget,const uid_code_settings *settings);
int uidCodeApplyRows(xui_widget widget,int part,const uid_code_rows *rows,const uid_code_settings *settings,float zoom);
int uidCodeApplyFind(xui_widget widget,const uid_code_settings *settings,int open_window);
int uidCodeCreate(xui_context context,xui_font font,const uid_document *doc,uid_id id,
                  float zoom,int show_find_window,xui_widget *out);

#endif
