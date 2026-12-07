#include "uid_code_edit.h"
#include "uid_input_fields.h"
#include "uid_internal.h"
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COUNT(A) (int)(sizeof(A)/sizeof(*(A)))
static const uid_code_option marker_kinds[]={
    {"breakpoint","断点",XUI_CODE_MARKER_BREAKPOINT},
    {"breakpointDisabled","禁用断点",XUI_CODE_MARKER_BREAKPOINT_DISABLED},
    {"executionLine","执行行",XUI_CODE_MARKER_EXECUTION_LINE},
    {"bookmark","书签",XUI_CODE_MARKER_BOOKMARK},
    {"modifiedLine","修改过的行",XUI_CODE_MARKER_MODIFIED_LINE},
    {"savedLine","已保存行",XUI_CODE_MARKER_SAVED_LINE},
    {"errorLine","错误行",XUI_CODE_MARKER_ERROR_LINE},
    {"warningLine","警告行",XUI_CODE_MARKER_WARNING_LINE},
    {"infoLine","提示行",XUI_CODE_MARKER_INFO_LINE}
};
static const uid_code_option indicator_styles[]={
    {"squiggle","波浪线",XUI_CODE_INDICATOR_SQUIGGLE},
    {"underline","下划线",XUI_CODE_INDICATOR_UNDERLINE},
    {"box","方框",XUI_CODE_INDICATOR_BOX},
    {"roundedBox","圆角框",XUI_CODE_INDICATOR_ROUNDED_BOX},
    {"background","背景",XUI_CODE_INDICATOR_BACKGROUND},
    {"textForeground","文字颜色",XUI_CODE_INDICATOR_TEXT_FOREGROUND},
    {"searchResult","搜索高亮",XUI_CODE_INDICATOR_SEARCH_RESULT}
};
static const uid_code_option severity_levels[]={
    {"error","错误",XUI_CODE_DIAGNOSTIC_ERROR},{"warning","警告",XUI_CODE_DIAGNOSTIC_WARNING},
    {"info","信息",XUI_CODE_DIAGNOSTIC_INFO},{"hint","提示",XUI_CODE_DIAGNOSTIC_HINT}
};
static const uid_code_option margin_kinds[]={
    {"lineNumber","行号",XUI_CODE_MARGIN_LINE_NUMBER},{"marker","标记",XUI_CODE_MARGIN_MARKER},
    {"fold","折叠",XUI_CODE_MARGIN_FOLD},{"change","修改",XUI_CODE_MARGIN_CHANGE},
    {"diagnostic","诊断",XUI_CODE_MARGIN_DIAGNOSTIC},{"custom","自定义",XUI_CODE_MARGIN_CUSTOM}
};
static const uid_code_option selection_flags[]={
    {"rect","矩形选区",XUI_CODE_SELECTION_RECT},{"reversed","反向选区",XUI_CODE_SELECTION_REVERSED},
    {"inactive","非活动选区",XUI_CODE_SELECTION_INACTIVE}
};
static const uid_code_option fold_flags[]={
    {"collapsed","初始折叠",XUI_CODE_FOLD_COLLAPSED},{"header","显示折叠标记",XUI_CODE_FOLD_HEADER},
    {"comment","注释",XUI_CODE_FOLD_COMMENT},{"preprocessor","预处理",XUI_CODE_FOLD_PREPROCESSOR},
    {"region","区域",XUI_CODE_FOLD_REGION},{"custom","自定义",XUI_CODE_FOLD_CUSTOM}
};
static const uid_code_option menu_commands[]={
    {"undo","撤销",XUI_CODE_COMMAND_UNDO},{"redo","重做",XUI_CODE_COMMAND_REDO},
    {"cut","剪切",XUI_CODE_COMMAND_CUT},{"copy","复制",XUI_CODE_COMMAND_COPY},
    {"paste","粘贴",XUI_CODE_COMMAND_PASTE},{"delete","删除",XUI_CODE_COMMAND_DELETE_FORWARD},
    {"selectAll","全选",XUI_CODE_COMMAND_SELECT_ALL},{"find","查找",XUI_CODE_COMMAND_OPEN_FIND},
    {"replace","替换",XUI_CODE_COMMAND_OPEN_REPLACE},{"gotoLine","转到行",XUI_CODE_COMMAND_GOTO_LINE},
    {"toggleComment","切换行注释",XUI_CODE_COMMAND_TOGGLE_LINE_COMMENT},
    {"toggleFold","切换折叠",XUI_CODE_COMMAND_FOLD_TOGGLE}
};
#define SYNTAX_KINDS(F) \
    F("text","正文",TEXT,DEFAULT) F("keyword","关键字",KEYWORD,KEYWORD) F("type","类型",TYPE,TYPE) \
    F("identifier","标识符",IDENTIFIER,IDENTIFIER) F("number","数字",NUMBER,NUMBER) \
    F("string","字符串",STRING,STRING) F("char","字符",CHAR,CHAR) F("comment","注释",COMMENT,COMMENT) \
    F("preprocessor","预处理指令",PREPROCESSOR,PREPROCESSOR) F("operator","运算符",OPERATOR,OPERATOR) \
    F("brace","括号",BRACE,BRACE) F("error","错误",ERROR,ERROR)
#define TOKEN(KEY,LABEL,TOKEN_KIND,STYLE) {KEY,LABEL,XUI_CODE_TOKEN_##TOKEN_KIND},
static const uid_code_option token_kinds[]={SYNTAX_KINDS(TOKEN)};
#undef TOKEN
#define STYLE(KEY,LABEL,TOKEN,STYLE_KIND) {KEY,LABEL,XUI_CODE_STYLE_##STYLE_KIND},
static const uid_code_option theme_styles[]={
    SYNTAX_KINDS(STYLE)
    {"selection","选区",XUI_CODE_STYLE_SELECTION},{"currentLine","当前行",XUI_CODE_STYLE_CURRENT_LINE},
    {"searchResult","搜索结果",XUI_CODE_STYLE_SEARCH_RESULT},{"matchedBrace","匹配括号",XUI_CODE_STYLE_MATCHED_BRACE},
    {"margin","边栏",XUI_CODE_STYLE_MARGIN},{"lineNumber","行号",XUI_CODE_STYLE_LINE_NUMBER},
    {"foldIcon","折叠图标",XUI_CODE_STYLE_FOLD_ICON},{"marker","标记",XUI_CODE_STYLE_MARKER},
    {"diagnosticError","错误诊断",XUI_CODE_STYLE_DIAGNOSTIC_ERROR},
    {"diagnosticWarning","警告诊断",XUI_CODE_STYLE_DIAGNOSTIC_WARNING},
    {"diagnosticInfo","信息诊断",XUI_CODE_STYLE_DIAGNOSTIC_INFO}
};
#undef STYLE
#undef SYNTAX_KINDS

#define NUMBER(KEY,LABEL,KIND,DEFAULT,MIN,MAX) {KEY,LABEL,KIND,DEFAULT,MIN,MAX,NULL,0}
#define INT(KEY,LABEL,DEFAULT,MIN,MAX) NUMBER(KEY,LABEL,UID_CODE_INT,DEFAULT,MIN,MAX)
#define TEXT(KEY,LABEL) NUMBER(KEY,LABEL,UID_CODE_STRING,0,0,0)
#define COLOR(KEY,LABEL,DEFAULT) NUMBER(KEY,LABEL,UID_CODE_COLOR,DEFAULT,0,UINT32_MAX)
#define BOOL(KEY,LABEL,DEFAULT) NUMBER(KEY,LABEL,UID_CODE_BOOL,DEFAULT,0,1)
#define ENUM(KEY,LABEL,DEFAULT,MIN,MAX,OPTIONS) {KEY,LABEL,UID_CODE_ENUM,DEFAULT,MIN,MAX,OPTIONS,COUNT(OPTIONS)}
#define FLAGS(KEY,LABEL,DEFAULT,OPTIONS) {KEY,LABEL,UID_CODE_FLAGS,DEFAULT,0,UINT32_MAX,OPTIONS,COUNT(OPTIONS)}
#define START INT("start","起始字节",0,0,INT32_MAX)
#define END INT("end","结束字节",1,1,INT32_MAX)
static const uid_code_field markers[]={
    INT("line","行号",1,1,INT32_MAX),ENUM("kind","类型",XUI_CODE_MARKER_BOOKMARK,1,INT32_MAX,marker_kinds),
    INT("flags","附加标志",0,0,UINT32_MAX),TEXT("tooltip","提示文字")
};
static const uid_code_field indicators[]={
    INT("id","编号",1,1,INT32_MAX),ENUM("style","样式",XUI_CODE_INDICATOR_SQUIGGLE,1,INT32_MAX,indicator_styles),
    START,END,INT("flags","附加标志",0,0,UINT32_MAX)
};
static const uid_code_field diagnostics[]={
    ENUM("severity","严重程度",XUI_CODE_DIAGNOSTIC_WARNING,XUI_CODE_DIAGNOSTIC_ERROR,XUI_CODE_DIAGNOSTIC_HINT,severity_levels),
    START,END,TEXT("code","诊断代码"),TEXT("message","消息"),TEXT("source","来源")
};
static const uid_code_field margins[]={
    INT("id","编号",1,1,INT32_MAX),ENUM("kind","边栏类型",XUI_CODE_MARGIN_LINE_NUMBER,1,INT32_MAX,margin_kinds),
    NUMBER("width","宽度",UID_CODE_FLOAT,26,0,XUI_LAYOUT_UNBOUNDED),
    BOOL("visible","显示",1),BOOL("clickable","可点击",0),BOOL("resizable","可调整宽度",0)
};
static const uid_code_field selections[]={
    INT("anchor","锚点字节",0,0,INT32_MAX),INT("caret","光标字节",0,0,INT32_MAX),
    INT("column","首选列",-1,-1,INT32_MAX),FLAGS("flags","选区状态",0,selection_flags)
};
static const uid_code_field folds[]={
    INT("startLine","起始行",1,1,INT32_MAX),INT("endLine","结束行",2,2,INT32_MAX),
    INT("level","嵌套层级",0,0,INT32_MAX),FLAGS("flags","折叠状态",XUI_CODE_FOLD_HEADER,fold_flags)
};
static const uid_code_field menus[]={
    ENUM("command","命令",XUI_CODE_COMMAND_COPY,1,INT32_MAX,menu_commands),TEXT("title","菜单文字")
};
static const uid_code_field styles[]={
    ENUM("style","样式",XUI_CODE_STYLE_KEYWORD,0,127,theme_styles),COLOR("foreground","文字颜色",0x233246FFu),
    COLOR("background","背景颜色",0),BOOL("bold","粗体",0),BOOL("italic","斜体",0),
    BOOL("underline","下划线",0),BOOL("strike","删除线",0)
};
static const uid_code_field tokens[]={
    ENUM("token","语法元素",XUI_CODE_TOKEN_TEXT,0,INT32_MAX,token_kinds),
    ENUM("style","使用样式",XUI_CODE_STYLE_DEFAULT,0,127,theme_styles)
};
#undef END
#undef START
#undef FLAGS
#undef ENUM
#undef BOOL
#undef COLOR
#undef TEXT
#undef INT
#undef NUMBER

#define PART(KEY,LABEL,FIELDS) {KEY,LABEL,FIELDS,COUNT(FIELDS)}
const uid_code_part_desc uidCodeParts[UID_CODE_PART_COUNT]={
    {"data.text","代码内容",NULL,0},{"find.pattern","查找与替换预览",NULL,0},
    PART("data.markers","行标记",markers),PART("data.indicators","文本标示",indicators),
    PART("data.diagnostics","诊断信息",diagnostics),PART("data.margins","编辑器边栏",margins),
    PART("data.selections","初始选区",selections),PART("data.folds","折叠范围",folds),
    PART("data.menuTitles","右键菜单文字",menus),PART("data.styles","代码样式",styles),
    PART("data.tokenStyles","语法着色映射",tokens)
};
#undef PART

int uidCodePart(const char *key)
{
    for (int i=0;i<UID_CODE_PART_COUNT;++i)
        if (!strcmp(key,uidCodeParts[i].key)) return i;
    return -1;
}

int uidCodeRowsAppend(uid_code_rows *rows,int part)
{
    if (rows->count>=UID_CODE_ROW_LIMIT) return UID_LIMIT;
    if (rows->count==rows->capacity) {
        int capacity=rows->capacity ? rows->capacity*2 : 8;
        uid_code_row *items=realloc(rows->items,(size_t)capacity*sizeof(*items));
        if (!items) return UID_ERROR;
        rows->items=items;
        rows->capacity=capacity;
    }
    const uid_code_part_desc *desc=&uidCodeParts[part];
    uid_code_row row={0};
    for (int i=0;i<desc->count;++i) row.cells[i].number=desc->fields[i].initial;
    rows->items[rows->count++]=row;
    return UID_OK;
}

void uidCodeRowsRemove(uid_code_rows *rows,int part,int index)
{
    for (int i=0;i<uidCodeParts[part].count;++i) free(rows->items[index].cells[i].text);
    --rows->count;
    memmove(rows->items+index,rows->items+index+1,(size_t)(rows->count-index)*sizeof(*rows->items));
}

void uidCodeRowsClear(uid_code_rows *rows,int part)
{
    while (rows->count) uidCodeRowsRemove(rows,part,rows->count-1);
    free(rows->items);
    *rows=(uid_code_rows){0};
}

int uidCodeReadPart(const uid_document *doc,uid_id id,int part,uid_code_rows *rows)
{
    uid_value value;
    int result=uidGetProperty(doc,id,uidCodeParts[part].key,&value);
    return result ? result : uidCodeRowsRead(value.text,part,rows);
}

static int key_matches(const char *a,const char *b)
{
    for (;;) {
        while (*a=='_' || *a=='-') ++a;
        while (*b=='_' || *b=='-') ++b;
        if (tolower((unsigned char)*a)!=tolower((unsigned char)*b)) return 0;
        if (!*a) return 1;
        ++a;
        ++b;
    }
}

static const char *legacy_enum_alias(const uid_code_field *field,const char *text)
{
    static const struct { const uid_code_option *options; const char *old,*key; } aliases[]={
        {theme_styles,"default","text"},{token_kinds,"default","text"},
        {theme_styles,"character","char"},{token_kinds,"character","char"},
        {theme_styles,"preproc","preprocessor"},{token_kinds,"preproc","preprocessor"},
        {theme_styles,"bracket","brace"},{token_kinds,"bracket","brace"},
        {theme_styles,"errorText","error"},{theme_styles,"selected","selection"},
        {theme_styles,"caretLine","currentLine"},{theme_styles,"search","searchResult"},
        {theme_styles,"matchBrace","matchedBrace"},{theme_styles,"gutter","margin"},
        {theme_styles,"fold","foldIcon"},{theme_styles,"markers","marker"},
        {theme_styles,"diagError","diagnosticError"},{theme_styles,"diagWarning","diagnosticWarning"},
        {theme_styles,"diagInfo","diagnosticInfo"},
        {marker_kinds,"bp","breakpoint"},{marker_kinds,"disabledBreakpoint","breakpointDisabled"},
        {marker_kinds,"execution","executionLine"},{marker_kinds,"modified","modifiedLine"},
        {marker_kinds,"saved","savedLine"},{marker_kinds,"error","errorLine"},
        {marker_kinds,"warning","warningLine"},{marker_kinds,"warn","warningLine"},{marker_kinds,"info","infoLine"},
        {indicator_styles,"wave","squiggle"},{indicator_styles,"rounded","roundedBox"},
        {indicator_styles,"back","background"},{indicator_styles,"foreground","textForeground"},
        {indicator_styles,"text","textForeground"},{indicator_styles,"search","searchResult"},
        {margin_kinds,"line","lineNumber"},{margin_kinds,"markers","marker"},{margin_kinds,"folding","fold"},
        {margin_kinds,"changes","change"},{margin_kinds,"diagnostics","diagnostic"},
        {severity_levels,"warn","warning"},{severity_levels,"information","info"},
        {menu_commands,"deleteForward","delete"},{menu_commands,"openFind","find"},
        {menu_commands,"openReplace","replace"},{menu_commands,"goTo","gotoLine"},
        {menu_commands,"toggleLineComment","toggleComment"},{menu_commands,"foldToggle","toggleFold"},
        {selection_flags,"column","rect"},{selection_flags,"reverse","reversed"},{selection_flags,"extra","inactive"},
        {fold_flags,"folded","collapsed"},{fold_flags,"preproc","preprocessor"}
    };
    for (int i=0;i<COUNT(aliases);++i)
        if (field->options==aliases[i].options && key_matches(text,aliases[i].old)) return aliases[i].key;
    return text;
}

int uidCodeFieldFromLegacy(const uid_code_field *field,const char *text,uid_code_cell *value)
{
    if (field->kind==UID_CODE_STRING) {
        if (!*text) return UID_OK;
        value->text=strdup(text);
        return value->text ? UID_OK : UID_ERROR;
    }
    if (!*text) return UID_OK;
    if (field->kind==UID_CODE_BOOL) {
        if (key_matches(text,"true") || key_matches(text,"yes") || key_matches(text,"on")) value->number=1;
        else if (key_matches(text,"false") || key_matches(text,"no") || key_matches(text,"off")) value->number=0;
        else if (text[0]=='0' || text[0]=='1') value->number=text[0]=='1';
        return UID_OK;
    }
    if (field->kind==UID_CODE_COLOR && text[0]=='#') {
        char *end;
        size_t digits=strlen(text+1);
        unsigned long parsed=strtoul(text+1,&end,16);
        if (!*end && (digits==6 || digits==8))
            value->number=digits==6 ? ((uint32_t)parsed<<8)|0xFFu : (uint32_t)parsed;
        return UID_OK;
    }
    if (field->kind==UID_CODE_ENUM) text=legacy_enum_alias(field,text);
    for (int i=0;field->kind==UID_CODE_ENUM && i<field->option_count;++i) {
        if (key_matches(text,field->options[i].key)) {
            value->number=field->options[i].value;
            return UID_OK;
        }
    }
    char *end;
    errno=0;
    double number=strtod(text,&end);
    if (end!=text && !*end && !errno && isfinite(number)) {
        if (field->max==UINT32_MAX && number<0 && number>=INT32_MIN) number=(uint32_t)(int32_t)number;
        value->number=fmax(field->min,fmin(field->max,field->kind==UID_CODE_FLOAT ? number : trunc(number)));
    } else if (field->kind==UID_CODE_FLAGS) {
        uint32_t mask=0;
        while (*text) {
            char flag[32];
            size_t length=strcspn(text,",; +");
            if (length && length<sizeof(flag)) {
                memcpy(flag,text,length);
                flag[length]=0;
                const char *key=legacy_enum_alias(field,flag);
                for (int i=0;i<field->option_count;++i)
                    if (key_matches(key,field->options[i].key)) mask|=(uint32_t)field->options[i].value;
            }
            text+=length;
            if (*text) ++text;
        }
        value->number=mask;
    }
    return UID_OK;
}

uid_code_settings uidCodeSettings(const uid_document *doc,uid_id id,float zoom)
{
#define N(KEY,DEFAULT) uid_num(doc,id,KEY,DEFAULT)
    uid_code_settings settings={.text=uid_text(doc,id,"data.text",UID_CODE_INITIAL),
        .language=uid_text(doc,id,"text.language","c"),.eol=(int)N("behavior.eolMode",XUI_CODE_EOL_LF),
        .sizing=(int)N("metrics.lineNumberSizing",0),.align=(int)N("metrics.lineNumberAlign",XUI_TEXT_ALIGN_RIGHT),
        .find_mode=(int)N("find.previewMode",0),.find_window=(int)N("behavior.findWindow",0),
        .find={.iSize=sizeof(xui_find_options_t),.sPattern=uid_text(doc,id,"find.pattern",""),
               .sReplacement=uid_text(doc,id,"find.replacement","")}};
#define BOOL(NAME,KEY,LABEL,DEFAULT) settings.NAME=N(KEY,DEFAULT)!=0;
    UID_CODE_BOOL_FIELDS(BOOL)
#undef BOOL
#define VALUE(NAME,KEY,LABEL,CATEGORY,DEFAULT,MIN,MAX) settings.NAME=N(KEY,DEFAULT);
    UID_CODE_NUMBER_FIELDS(VALUE)
#undef VALUE
    settings.find.iStartOffset=(int)N("find.startOffset",0);
    settings.find.iRangeStart=(int)N("find.rangeStart",0);
    settings.find.iRangeEnd=(int)N("find.rangeEnd",0);
#define FIND(KEY,LABEL,FLAG,DEFAULT) if (N(KEY,DEFAULT)) settings.find.iFlags|=FLAG;
    UID_TEXT_FIND_FLAGS(FIND)
#undef FIND
#undef N
    settings.scroll_x*=zoom;
    settings.scroll_y*=zoom;
    settings.padding=fminf(64,settings.padding*zoom);
    if (settings.whitespace) settings.display|=XUI_CODE_EDIT_SHOW_WHITESPACE;
    if (settings.show_eol) settings.display|=XUI_CODE_EDIT_SHOW_EOL;
    if (settings.guides) settings.display|=XUI_CODE_EDIT_SHOW_INDENT_GUIDES;
    if (settings.expand_tabs) settings.display|=XUI_CODE_EDIT_EXPAND_TABS;
    return settings;
}

void uidCodeBaseStyles(const uid_document *doc,uid_id id,xui_code_style_t styles[XUI_CODE_STYLE_COUNT])
{
#define R(KEY,DEFAULT) ((uint32_t)uid_num(doc,id,"theme." KEY,DEFAULT))
    const uint32_t text=R("textColor",0x233246FFu),gutter=R("marginColor",0xF0F4F8FFu);
    const uint32_t line=R("lineNumberColor",0x6B7F95FFu);
#define STYLE(ID,FG,BG,FLAGS) [XUI_CODE_STYLE_##ID]={.iSize=sizeof(xui_code_style_t),.iForeground=FG,.iBackground=BG,.iFlags=FLAGS}
    const xui_code_style_t defaults[XUI_CODE_STYLE_COUNT]={
        STYLE(DEFAULT,text,R("backgroundColor",0xFFFFFFFFu),0),
        STYLE(KEYWORD,R("keywordColor",0x1F5FA8FFu),0,XUI_CODE_STYLE_BOLD),
        STYLE(TYPE,R("typeColor",0x8A4CB8FFu),0,0),
        STYLE(IDENTIFIER,R("identifierColor",0x233246FFu),0,0),
        STYLE(NUMBER,R("numberColor",0xB45F06FFu),0,0),
        STYLE(STRING,R("stringColor",0x2F7D32FFu),0,0),
        STYLE(CHAR,R("charColor",0x2F7D32FFu),0,0),
        STYLE(COMMENT,R("commentColor",0x6B7F95FFu),0,XUI_CODE_STYLE_ITALIC),
        STYLE(PREPROCESSOR,R("preprocessorColor",0x9C4D7BFFu),0,0),
        STYLE(OPERATOR,R("operatorColor",0x34475DFFu),0,0),
        STYLE(BRACE,R("braceColor",0x34475DFFu),0,0),
        STYLE(ERROR,R("errorColor",0xB42318FFu),0,XUI_CODE_STYLE_UNDERLINE),
        STYLE(SELECTION,R("selectionTextColor",0x12365CFFu),R("selectionColor",0xD7E8FFFFu),0),
        STYLE(CURRENT_LINE,text,R("currentLineColor",0xF3F8FFFFu),0),
        STYLE(SEARCH_RESULT,R("searchTextColor",0x233246FFu),R("searchColor",0xFFE08AFFu),0),
        STYLE(MATCHED_BRACE,R("matchedBraceColor",0x0F5132FFu),R("matchedBraceBackground",0xD1F2DDFFu),XUI_CODE_STYLE_BOLD),
        STYLE(MARGIN,line,gutter,0),STYLE(LINE_NUMBER,line,gutter,0),
        STYLE(FOLD_ICON,R("foldIconColor",0x52657AFFu),gutter,0),
        STYLE(MARKER,R("markerColor",0x317ED6FFu),0,0),
        STYLE(DIAGNOSTIC_ERROR,R("diagnosticErrorColor",0xD64856FFu),0,0),
        STYLE(DIAGNOSTIC_WARNING,R("diagnosticWarningColor",0xD68910FFu),0,0),
        STYLE(DIAGNOSTIC_INFO,R("diagnosticInfoColor",0x317ED6FFu),0,0)
    };
    memcpy(styles,defaults,sizeof(defaults));
#undef STYLE
#undef R
}

xui_code_style_t uidCodeStyleRow(const uid_code_row *row)
{
    uint32_t flags=0;
    if (row->cells[3].number) flags|=XUI_CODE_STYLE_BOLD;
    if (row->cells[4].number) flags|=XUI_CODE_STYLE_ITALIC;
    if (row->cells[5].number) flags|=XUI_CODE_STYLE_UNDERLINE;
    if (row->cells[6].number) flags|=XUI_CODE_STYLE_STRIKE;
    return (xui_code_style_t){.iSize=sizeof(xui_code_style_t),.iForeground=(uint32_t)row->cells[1].number,
        .iBackground=(uint32_t)row->cells[2].number,.iFlags=flags};
}

int uidCodeOffset(const char *text,int offset)
{
    int length=(int)strlen(text);
    if (offset>=length) return length;
    while (offset>0 && ((unsigned char)text[offset]&0xC0u)==0x80u) --offset;
    return offset;
}

int uidCodeLineCount(const char *text)
{
    int count=1;
    for (;*text;++text)
        if (*text=='\n' || (*text=='\r' && text[1]!='\n')) ++count;
    return count;
}

#define TRY(CALL) do { int result_=(CALL); if (result_!=XUI_OK) return result_; } while (0)
int uidCodeConfigure(xui_widget widget,const uid_code_settings *settings)
{
    TRY(xuiCodeEditSetText(widget,settings->text));
    TRY(xuiCodeEditSetLanguage(widget,settings->language));
    TRY(xuiCodeEditSetReadonly(widget,settings->read_only));
    TRY(xuiCodeEditSetWordWrap(widget,settings->wrap));
    TRY(xuiCodeEditSetEolMode(widget,settings->eol));
    TRY(xuiCodeEditSetTabColumns(widget,settings->tab_columns));
    TRY(xuiCodeEditSetIndentColumns(widget,settings->indent_columns));
    return xuiCodeEditSetDisplayOptions(widget,settings->display);
}

#if !defined(XIDE_XUI_CODE_LINE_NUMBER_LAYOUT)
/* The bundled older SDK accepts a native gutter painter. It has no separate
   line-number layout setter, so keep the real margin, hit testing and events. */
static xui_font code_font(xui_widget widget)
{
    xui_font font=xuiCodeEditGetFont(widget);
    return font ? font : xuiGetDefaultFont(xuiWidgetGetContext(widget));
}

static int draw_line_number(xui_widget widget,int id,int line,xui_draw_context draw,xui_rect_t rect,void *user)
{
    (void)id;
    xui_proxy_t proxy;
    if (xuiGetProxy(xuiWidgetGetContext(widget),&proxy)!=XUI_OK || !proxy.drawText) return XUI_OK;
    uintptr_t params=(uintptr_t)user;
    uint32_t alignment=(uint32_t)(params&3u);
    float padding=fminf((float)(params>>2)/1024,fmaxf(0,(rect.fW-1)*.5f));
    int start,caret_line=-1,column;
    if (!xuiCodeSelectionGetRange(xuiCodeEditGetSelection(widget),&start,&column))
        (void)xuiCodeDocumentOffsetToLineColumn(xuiCodeEditGetDocument(widget),column,&caret_line,&start);
    xui_code_style_t line_style={.iSize=sizeof(line_style)};
    TRY(xuiCodeThemeGetStyle(xuiCodeEditGetTheme(widget),XUI_CODE_STYLE_LINE_NUMBER,&line_style));
    if (line==caret_line && proxy.drawRectFill)
        TRY(proxy.drawRectFill(&proxy,draw,rect,0xE2E8F0FFu));
    char label[24];
    snprintf(label,sizeof(label),"%d",line+1);
    const xui_text_item_t item={.iSize=sizeof(item),.pFont=code_font(widget),.sText=label,.iTextSize=-1};
    rect.fX+=(int)lroundf(padding);
    rect.fW-=(int)lroundf(2*padding);
    if (!item.pFont || rect.fW<1) return XUI_OK;
    return proxy.drawText(&proxy,draw,&item,rect,line_style.iForeground,alignment|XUI_TEXT_ALIGN_TOP|XUI_TEXT_CLIP);
}

static void legacy_number_layout(xui_widget widget,xui_code_margin_desc_t *margin,
                                 const uid_code_settings *settings,int automatic)
{
    if (margin->iKind!=XUI_CODE_MARGIN_LINE_NUMBER) return;
    uint32_t padding=(uint32_t)lroundf(settings->padding*1024);
    margin->pUser=(void *)(uintptr_t)((padding<<2)|(uint32_t)settings->align);
    margin->onRender=draw_line_number;
    if (automatic) {
        char label[24];
        snprintf(label,sizeof(label),"%d",xuiCodeDocumentGetLineCount(xuiCodeEditGetDocument(widget)));
        const xui_text_item_t item={.iSize=sizeof(item),.pFont=code_font(widget),.sText=label,.iTextSize=-1};
        xui_proxy_t proxy;
        xui_vec2_t size;
        if (item.pFont && xuiGetProxy(xuiWidgetGetContext(widget),&proxy)==XUI_OK && proxy.textMeasure &&
            proxy.textMeasure(&proxy,&item,&size)==XUI_OK)
            margin->fWidth=fmaxf(12,ceilf(size.fX+2*settings->padding));
    }
}
#endif

static int apply_margins(xui_widget widget,const uid_code_rows *rows,const uid_code_settings *settings,float zoom)
{
    int automatic=settings->sizing==1 || (settings->sizing==0 && !rows->count);
#if defined(XIDE_XUI_CODE_LINE_NUMBER_LAYOUT)
    TRY(xuiCodeEditSetLineNumberLayout(widget,automatic,settings->padding,(uint32_t)settings->align));
#endif
    xui_code_margin_model model=xuiCodeEditGetMargins(widget);
    if (!rows->count) {
        TRY(xuiCodeEditSetDefaultMargins(widget,settings->numbers,settings->markers,settings->folds,settings->diagnostics));
        for (int i=0;i<xuiCodeMarginModelGetCount(model);++i) {
#if defined(XIDE_XUI_CODE_LINE_NUMBER_LAYOUT)
            xui_code_margin_state_t state={.iSize=sizeof(state)};
            TRY(xuiCodeMarginModelGetState(model,i,&state));
#else
            xui_code_margin_info_t state={.iSize=sizeof(state)};
            TRY(xuiCodeMarginModelGet(model,i,&state));
            if (state.iKind==XUI_CODE_MARGIN_LINE_NUMBER) {
                xui_code_margin_desc_t desc={.iSize=sizeof(desc),.iId=state.iId,.iKind=state.iKind,
                    .fWidth=state.fWidth,.iFlags=state.iFlags,.onEvent=state.onEvent};
                legacy_number_layout(widget,&desc,settings,automatic);
                TRY(xuiCodeMarginModelAdd(model,&desc));
            }
#endif
            if (state.iKind==XUI_CODE_MARGIN_CHANGE)
                return xuiCodeMarginModelSetVisible(model,state.iId,settings->changes);
        }
        return XUI_OK;
    }
    xuiCodeMarginModelClear(model);
    for (int i=0;i<rows->count;++i) {
        const uid_code_cell *cell=rows->items[i].cells;
        uint32_t flags=cell[3].number ? XUI_CODE_MARGIN_VISIBLE : 0;
        if (cell[4].number) flags|=XUI_CODE_MARGIN_CLICKABLE;
        if (cell[5].number) flags|=XUI_CODE_MARGIN_RESIZABLE;
        xui_code_margin_desc_t desc={.iSize=sizeof(desc),.iId=(int)cell[0].number,.iKind=(int)cell[1].number,
            .fWidth=fminf((float)cell[2].number*zoom,XUI_LAYOUT_UNBOUNDED),.iFlags=flags};
#if !defined(XIDE_XUI_CODE_LINE_NUMBER_LAYOUT)
        legacy_number_layout(widget,&desc,settings,automatic);
#endif
        TRY(xuiCodeMarginModelAdd(model,&desc));
    }
    return XUI_OK;
}

static int apply_annotations(xui_widget widget,int part,const uid_code_rows *rows,const char *text)
{
    xui_code_annotation_store store=xuiCodeEditGetAnnotations(widget);
    if (part==UID_CODE_MARKERS) {
        int cleared=xuiCodeAnnotationClearMarkers(store,-1);
        if (cleared!=XUI_OK && cleared!=XUI_ERROR_UNSUPPORTED) return cleared;
        for (int i=0;i<rows->count;++i) {
            const uid_code_cell *cell=rows->items[i].cells;
            TRY(xuiCodeAnnotationSetMarker(store,(int)cell[0].number-1,(int)cell[1].number,(uint32_t)cell[2].number,cell[3].text,0));
        }
        return XUI_OK;
    }
    if (part==UID_CODE_INDICATORS) {
        int cleared=xuiCodeAnnotationClearIndicators(store,0);
        if (cleared!=XUI_OK && cleared!=XUI_ERROR_UNSUPPORTED) return cleared;
        for (int i=0;i<rows->count;++i) {
            const uid_code_cell *cell=rows->items[i].cells;
            int start=uidCodeOffset(text,(int)cell[2].number),end=uidCodeOffset(text,(int)cell[3].number);
            if (end>start)
                TRY(xuiCodeAnnotationSetIndicator(store,(int)cell[0].number,(int)cell[1].number,start,end,(uint32_t)cell[4].number,0));
        }
        return XUI_OK;
    }
    xui_code_diagnostic_t diagnostics_rows[UID_CODE_ROW_LIMIT];
    int count=0;
    for (int i=0;i<rows->count;++i) {
        const uid_code_cell *cell=rows->items[i].cells;
        int start=uidCodeOffset(text,(int)cell[1].number),end=uidCodeOffset(text,(int)cell[2].number);
        if (end<=start) continue;
        diagnostics_rows[count++]=(xui_code_diagnostic_t){.iSize=sizeof(*diagnostics_rows),.tRange={start,end},
            .iSeverity=(int)cell[0].number,.sCode=cell[3].text,.sMessage=cell[4].text,.sSource=cell[5].text};
    }
    return count ? xuiCodeAnnotationSetDiagnostics(store,diagnostics_rows,count) : xuiCodeAnnotationClearDiagnostics(store);
}

static int apply_selections(xui_widget widget,const uid_code_rows *rows,const char *text)
{
    xui_code_document document=xuiCodeEditGetDocument(widget);
    xui_code_selection_model selection=xuiCodeEditGetSelection(widget);
    xuiCodeSelectionClear(selection);
    if (!rows->count) return xuiCodeSelectionSetRange(selection,document,0,0);
    for (int i=0;i<rows->count;++i) {
        const uid_code_cell *cell=rows->items[i].cells;
        xui_code_selection_t state={.iSize=sizeof(state),
            .iAnchorOffset=uidCodeOffset(text,(int)cell[0].number),.iCaretOffset=uidCodeOffset(text,(int)cell[1].number),
            .iPreferredColumn=(int)cell[2].number,.iFlags=(uint32_t)cell[3].number};
        TRY(i ? xuiCodeSelectionAdd(selection,&state) : xuiCodeSelectionSetState(selection,document,&state));
    }
    return XUI_OK;
}

static int apply_folds(xui_widget widget,const uid_code_rows *rows,const char *text)
{
    xui_code_fold_state state=xuiCodeEditGetFoldState(widget);
    int lines=uidCodeLineCount(text);
    xui_code_fold_range_t ranges[UID_CODE_ROW_LIMIT];
    int count=0;
    for (int i=0;i<rows->count;++i) {
        const uid_code_cell *cell=rows->items[i].cells;
        int start=(int)fmin(lines,cell[0].number)-1,end=(int)fmin(lines,cell[1].number)-1;
        if (end<=start) continue;
        ranges[count++]=(xui_code_fold_range_t){.iSize=sizeof(*ranges),.iStartLine=start,.iEndLine=end,
            .iLevel=(int)cell[2].number,.iFlags=(uint32_t)cell[3].number};
    }
    if (count) return xuiCodeFoldStateSetRanges(state,ranges,count);
    xuiCodeFoldStateClear(state);
    return XUI_OK;
}

int uidCodeApplyRows(xui_widget widget,int part,const uid_code_rows *rows,const uid_code_settings *settings,float zoom)
{
    switch (part) {
    case UID_CODE_MARGINS: return apply_margins(widget,rows,settings,zoom);
    case UID_CODE_MARKERS:
    case UID_CODE_INDICATORS:
    case UID_CODE_DIAGNOSTICS: return apply_annotations(widget,part,rows,settings->text);
    case UID_CODE_FOLDS: return apply_folds(widget,rows,settings->text);
    case UID_CODE_SELECTIONS: return apply_selections(widget,rows,settings->text);
    case UID_CODE_MENUS:
        for (int i=0;i<COUNT(menu_commands);++i) TRY(xuiCodeEditSetMenuTitle(widget,menu_commands[i].value,""));
        for (int i=0;i<rows->count;++i) {
            const uid_code_cell *cell=rows->items[i].cells;
            TRY(xuiCodeEditSetMenuTitle(widget,(int)cell[0].number,cell[1].text ? cell[1].text : ""));
        }
        return XUI_OK;
    case UID_CODE_STYLES:
        for (int i=0;i<rows->count;++i) {
            xui_code_style_t style=uidCodeStyleRow(&rows->items[i]);
            TRY(xuiCodeEditSetStyle(widget,(int)rows->items[i].cells[0].number,&style));
        }
        return XUI_OK;
    case UID_CODE_TOKENS: {
        xui_code_theme theme=xuiCodeEditGetTheme(widget);
        for (int i=0;i<COUNT(token_kinds);++i) {
            int kind=token_kinds[i].value;
            TRY(xuiCodeThemeMapTokenKind(theme,kind,kind));
        }
        for (int i=0;i<rows->count;++i) {
            const uid_code_cell *cell=rows->items[i].cells;
            TRY(xuiCodeThemeMapTokenKind(theme,(int)cell[0].number,(int)cell[1].number));
        }
        return XUI_OK;
    }
    default: return UID_INVALID;
    }
}

int uidCodeApplyFind(xui_widget widget,const uid_code_settings *settings,int open_window)
{
    const xui_find_options_t *find=&settings->find;
    int result=xuiCodeEditClearFind(widget);
    if (!result && *find->sPattern && settings->find_mode) {
        if (settings->find_mode==3) {
            int count;
            result=xuiCodeEditFindAll(widget,find,&count);
        } else if (settings->find_mode==2 || (find->iFlags&XUI_FIND_BACKWARD)) {
            result=xuiCodeEditFindPrevious(widget,find);
        } else {
            result=xuiCodeEditFindNext(widget,find);
        }
    }
    if (result!=XUI_OK && result!=XUI_ERROR_NOT_FOUND) return result;
    if (open_window && settings->find_window)
        return xuiCodeEditOpenFindWithOptions(widget,settings->find_window==2,find);
    return XUI_OK;
}

int uidCodeCreate(xui_context context,xui_font font,const uid_document *doc,uid_id id,
                  float zoom,int show_find_window,xui_widget *out)
{
    *out=NULL;
    const xui_code_edit_desc_t desc={.iSize=sizeof(desc),.pFont=font};
    int result=xuiCodeEditCreate(context,out,&desc);
    if (result) return result;
    uid_code_settings settings=uidCodeSettings(doc,id,zoom);
    result=uidCodeConfigure(*out,&settings);
    xui_code_style_t style[XUI_CODE_STYLE_COUNT];
    uidCodeBaseStyles(doc,id,style);
    for (int i=0;!result && i<XUI_CODE_STYLE_COUNT;++i) result=xuiCodeEditSetStyle(*out,i,&style[i]);
    for (int part=UID_CODE_MARKERS;!result && part<UID_CODE_PART_COUNT;++part) {
        uid_code_rows rows={0};
        result=uidCodeReadPart(doc,id,part,&rows);
        if (!result) result=uidCodeApplyRows(*out,part,&rows,&settings,zoom);
        uidCodeRowsClear(&rows,part);
    }
    /* An unfinished regex is valid authored data while the inspector is being edited. */
    if (!result) (void)uidCodeApplyFind(*out,&settings,show_find_window);
    if (!result) result=xuiCodeEditSetScroll(*out,settings.scroll_x,settings.scroll_y);
    if (result) {
        (void)xuiWidgetDestroy(*out);
        *out=NULL;
    }
    return result;
}
#undef TRY
#undef COUNT
