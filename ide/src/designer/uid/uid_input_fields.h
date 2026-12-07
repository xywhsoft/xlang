#ifndef UID_INPUT_FIELDS_H
#define UID_INPUT_FIELDS_H

#include "uidesign.h"
#include "xui.h"

enum { UID_INPUT_TAGS=1, UID_INPUT_NUMBER, UID_INPUT_MULTILINE, UID_INPUT_COMBO, UID_INPUT_SINGLE };
enum { UID_INPUT_DECORATION_LIMIT=XUI_TABS_PAGE_CAPACITY, UID_INPUT_DECORATION_COLORS=4 };

#define UID_TAG_INITIAL "[\"alpha\",\"beta\"]"
#define UID_TAG_PLACEHOLDER "Add tag"
#define UID_NUMERIC_PLACEHOLDER "0"
#define UID_TEXT_INITIAL "Line 1\nLine 2\nLine 3"
#define UID_TEXT_PLACEHOLDER "Multi-line text"

#define UID_INPUT_BASE_COLORS(F,P,TEXT) \
    F(iBackgroundColor,"appearance.backgroundColor","背景",P "background.color",0xFFFFFFFFu) \
    F(iTextColor,"appearance.textColor","文字",P "text.color",TEXT) \
    F(iBorderColor,"appearance.borderColor","边框",P "border.color",0x9EB6D1FFu) \
    F(iFocusBorderColor,"appearance.focusBorderColor","焦点边框",P "border.focus_color",0x317ED6FFu)
#define UID_INPUT_PLACEHOLDER_COLORS(F,P,HOVER) \
    F(iPlaceholderColor,"appearance.placeholderColor","占位文字",P "placeholder.color",0x8794A6FFu) \
    F(iDisabledTextColor,"appearance.disabledTextColor","禁用文字",P "text.disabled_color",0x96A0ACFFu) \
    F(iHoverBackgroundColor,"appearance.hoverBackgroundColor","悬停背景",P "background.hover_color",HOVER)
#define UID_INPUT_DISABLED_COLORS(F,P,HOVER) \
    F(iDisabledBackgroundColor,"appearance.disabledBackgroundColor","禁用背景",P "background.disabled_color",0xF2F5F9FFu) \
    F(iHoverBorderColor,"appearance.hoverBorderColor","悬停边框",P "border.hover_color",HOVER)
#define UID_INPUT_CURSOR_COLORS(F,P) \
    F(iSelectionColor,"appearance.selectionColor","选区",P "selection.color",0x2F80ED4Eu) \
    F(iCursorColor,"appearance.cursorColor","光标",P "cursor.color",0x215EAAFFu)
#define UID_SINGLE_INPUT_BASE_COLORS(F) UID_INPUT_BASE_COLORS(F,"input.",0x233246FFu)
#define UID_SINGLE_INPUT_EXTENDED_COLORS(F) \
    UID_INPUT_PLACEHOLDER_COLORS(F,"input.",0xF9FCFFFFu) \
    UID_INPUT_DISABLED_COLORS(F,"input.",0x69A6E2FFu) \
    UID_INPUT_CURSOR_COLORS(F,"input.")
#define UID_SINGLE_INPUT_ERROR_COLORS(F) \
    F(iErrorBackgroundColor,"appearance.errorBackgroundColor","错误背景","input.error.background_color",0xFFF2F3FFu) \
    F(iErrorBorderColor,"appearance.errorBorderColor","错误边框","input.error.border_color",0xD64856FFu)
#define UID_SINGLE_INPUT_NUMBERS(F) \
    F("text.maxLength","最大字节数",UID_NUMBER,0,0,INT_MAX,MaxLength) \
    F("behavior.password","密码掩码",UID_BOOL,0,0,1,Password) \
    F("behavior.readonly","只读",UID_BOOL,0,0,1,Readonly) \
    F("behavior.error","错误状态",UID_BOOL,0,0,1,Error)
#define UID_TAG_BASE_COLORS(F) \
    F(iBackgroundColor,"appearance.backgroundColor","背景","taginput.background.color",0xFFFFFFFFu) \
    F(iBorderColor,"appearance.borderColor","边框","taginput.border.color",0x9EB6D1FFu) \
    F(iFocusBorderColor,"appearance.focusBorderColor","焦点边框","taginput.border.focus_color",0x317ED6FFu) \
    F(iTagBackgroundColor,"appearance.tagBackgroundColor","标签背景","taginput.tag.background_color",0xEAF3FFFFu) \
    F(iTagTextColor,"appearance.tagTextColor","标签文字","taginput.tag.text_color",0x1C66B0FFu)
#define UID_TAG_EXTENDED_COLORS(F) \
    F(iTextColor,"appearance.textColor","输入文字","taginput.text.color",0x1F2937FFu) \
    UID_INPUT_PLACEHOLDER_COLORS(F,"taginput.",0xFAFDFFFFu) \
    F(iFocusBackgroundColor,"appearance.focusBackgroundColor","焦点背景","taginput.background.focus_color",0xFFFFFFFFu) \
    UID_INPUT_DISABLED_COLORS(F,"taginput.",0x7EB0E2FFu) \
    F(iTagHoverBackgroundColor,"appearance.tagHoverBackgroundColor","标签悬停背景","taginput.tag.hover_background_color",0xEBF1F8FFu) \
    F(iTagCloseColor,"appearance.tagCloseColor","删除图标","taginput.tag.close_color",0x748090FFu) \
    F(iTagCloseHoverColor,"appearance.tagCloseHoverColor","删除图标悬停","taginput.tag.close_hover_color",0x424E5EFFu)
#define UID_NUMERIC_BASE_COLORS(F) UID_INPUT_BASE_COLORS(F,"numeric_input.",0x233246FFu)
#define UID_NUMERIC_EXTENDED_COLORS(F) \
    UID_INPUT_PLACEHOLDER_COLORS(F,"numeric_input.",0xF9FCFFFFu) \
    UID_INPUT_DISABLED_COLORS(F,"numeric_input.",0x69A6E2FFu) \
    F(iErrorBackgroundColor,"appearance.errorBackgroundColor","错误背景","numeric_input.error.background_color",0xFFF2F3FFu) \
    F(iErrorBorderColor,"appearance.errorBorderColor","错误边框","numeric_input.error.border_color",0xD64856FFu) \
    UID_INPUT_CURSOR_COLORS(F,"numeric_input.")
#define UID_NUMERIC_SPINNER_COLORS(F) \
    F(iSpinnerColor,"appearance.spinnerColor","步进按钮","numeric_input.spinner.color",0xEFF5FCFFu) \
    F(iSpinnerHoverColor,"appearance.spinnerHoverColor","步进按钮悬停","numeric_input.spinner.hover_color",0xDCEBFBFFu) \
    F(iSpinnerActiveColor,"appearance.spinnerActiveColor","步进按钮按下","numeric_input.spinner.active_color",0xC8DDF5FFu) \
    F(iSpinnerBorderColor,"appearance.spinnerBorderColor","步进按钮边框","numeric_input.spinner.border_color",0x9EB6D1FFu) \
    F(iSpinnerIconColor,"appearance.spinnerIconColor","步进按钮图标","numeric_input.spinner.icon_color",0x34475DFFu) \
    F(iSpinnerDisabledIconColor,"appearance.spinnerDisabledIconColor","步进图标禁用","numeric_input.spinner.icon_disabled_color",0x9AA8BAFFu)
#define UID_TEXT_BASE_COLORS(F) UID_INPUT_BASE_COLORS(F,"textedit.",0x233246FFu)
#define UID_TEXT_EXTENDED_COLORS(F) \
    UID_INPUT_PLACEHOLDER_COLORS(F,"textedit.",0xF9FCFFFFu) \
    UID_INPUT_DISABLED_COLORS(F,"textedit.",0x69A6E2FFu) \
    UID_INPUT_CURSOR_COLORS(F,"textedit.") \
    F(iFindResultColor,"appearance.findResultColor","查找高亮","textedit.find.result_color",0xFFEB8096u) \
    F(iFindActiveColor,"appearance.findActiveColor","当前匹配高亮","textedit.find.active_color",0xFFB74DBEu)
#define UID_TEXT_GUTTER_COLORS(F) \
    F(iLineNumberColor,"appearance.lineNumberColor","行号文字","textedit.line_number.color",0x6B7F95FFu) \
    F(iLineNumberBackgroundColor,"appearance.lineNumberBackgroundColor","行号背景","textedit.line_number.background_color",0xF3F7FBFFu) \
    F(iLineNumberBorderColor,"appearance.lineNumberBorderColor","行号区域边框","textedit.line_number.border_color",0xCFDAE7FFu)

#define UID_TAG_METRICS(F) \
    F(fBorderWidth,"metrics.borderWidth","边框宽度","taginput.border.width",1,0,128) \
    F(fTagHeight,"metrics.tagHeight","标签高度","taginput.tag.height",22,1,4096)
#define UID_NUMERIC_METRICS(F) \
    F(fSpinnerWidth,"metrics.spinnerWidth","步进按钮宽度","numeric_input.spinner.width",22,1,4096) \
    F(fBorderWidth,"metrics.borderWidth","边框宽度","numeric_input.border.width",1,0,128)
#define UID_TEXT_METRICS(F) \
    F(fLineNumberWidth,"metrics.lineNumberWidth","行号区域宽度","textedit.line_number.width",42,0,4096) \
    F(fBorderWidth,"metrics.borderWidth","边框宽度","textedit.border.width",1,0,128) \
    F(fLineGap,"metrics.lineGap","行间距","textedit.line_gap",2,0,4096)

#define UID_TEXT_FIND_FLAGS(F) \
    F("find.caseSensitive","区分大小写",XUI_FIND_CASE_SENSITIVE,0) \
    F("find.wholeWord","全字匹配",XUI_FIND_WHOLE_WORD,0) \
    F("find.regex","正则表达式",XUI_FIND_REGEX,0) \
    F("find.escape","解析转义",XUI_FIND_ESCAPE,0) \
    F("find.selection","仅查找选区",XUI_FIND_SELECTION,0) \
    F("find.wrap","循环查找",XUI_FIND_WRAP,1) \
    F("find.backward","向前查找",XUI_FIND_BACKWARD,0)

typedef struct uid_tag_items {
    char *items[XUI_TAG_INPUT_TAG_CAPACITY];
    int count;
} uid_tag_items;

typedef struct uid_input_titles {
    char *text[XUI_INPUT_MENU_COUNT];
} uid_input_titles;

typedef struct uid_input_decoration_row {
    char *text,*source;
    int side,kind,visibility,icon;
    double width,padding,crop[4];
    uint32_t colors[UID_INPUT_DECORATION_COLORS];
} uid_input_decoration_row;

typedef struct uid_input_decorations {
    uid_input_decoration_row rows[UID_INPUT_DECORATION_LIMIT];
    int count;
} uid_input_decorations;

extern const char *const uidInputMenuKeys[XUI_INPUT_MENU_COUNT];
extern const char *const uidInputMenuLabels[XUI_INPUT_MENU_COUNT];

int uidInputKind(const char *type);
const uid_property_desc *uidSingleInputProperties(int *count);
int uidSingleInputIsProperty(const char *key);
int uidSingleInputBaseColorsAuthored(const uid_document *document,uid_id id);
int uidInputDecorationsGet(const uid_document *document,uid_id node,uid_input_decorations *decorations);
int uidInputDecorationsRead(const char *json,uid_input_decorations *decorations);
int uidInputDecorationsWrite(const uid_input_decorations *decorations,char **out);
void uidInputDecorationsClear(uid_input_decorations *decorations);
void uidInputDecorationRowClear(uid_input_decoration_row *row);
xui_input_decoration_desc_t uidInputDecorationDesc(const uid_input_decoration_row *row,xui_surface surface,float zoom);
int uidInputDecorationsApply(xui_widget widget,const uid_input_decorations *decorations,
                             const xui_surface *surfaces,float zoom);
int uidTagItemsRead(const char *json,uid_tag_items *items);
int uidTagItemsWrite(const uid_tag_items *items,char **out);
void uidTagItemsClear(uid_tag_items *items);
int uidTagItemsGet(const uid_document *document,uid_id node,uid_tag_items *items);
int uidTagItemsApply(xui_widget widget,const uid_tag_items *items,int *visibleRows);
int uidTagHit(xui_widget widget,float x,float y,int *close);
int uidInputTitlesRead(const char *json,uid_input_titles *titles);
int uidInputTitlesWrite(const uid_input_titles *titles,char **out);
void uidInputTitlesClear(uid_input_titles *titles);
int uidInputTitlesGet(const uid_document *document,uid_id node,uid_input_titles *titles);
int uidInputMenuCommand(const char *key);
int uidInputMenuSet(xui_widget widget,int kind,int command,const char *title);
int uidInputCreate(xui_context context,xui_font font,int kind,xui_widget *out);
void uidNumericRange(const uid_document *document,uid_id id,double *minimum,double *maximum);
int uidInputStyle(xui_widget widget,const uid_document *document,uid_id id,int kind,float zoom,int design);
xui_find_options_t uidTextFindOptions(const uid_document *document,uid_id id);
void uidTextFindScope(xui_find_options_t *options,int selectionStart,int selectionEnd);
int uidTextFindHasRange(const xui_find_options_t *options);
int uidTextFindPreview(xui_widget widget,const xui_find_options_t *options,int mode);
int uidTextFindWindow(xui_widget widget,const xui_find_options_t *options,int mode);
#endif
