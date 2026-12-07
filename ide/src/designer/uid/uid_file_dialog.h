#ifndef UID_FILE_DIALOG_FIELDS_H
#define UID_FILE_DIALOG_FIELDS_H

#include "uidesign.h"
#include "xui.h"

#define UID_FILE_DIALOG_LIMIT 64
#define UID_FILE_DIALOG_TITLE "Open File"
#define UID_FILE_DIALOG_FILTERS "[{\"text\":\"All Files (*.*)\",\"pattern\":\"*.*\"},{\"text\":\"Text Files (*.txt)\",\"pattern\":\"*.txt\"}]"
#define UID_FILE_DIALOG_ROOTS "[{\"text\":\"Project\",\"path\":\".\",\"selected\":true},{\"text\":\"Desktop\",\"path\":\"%USERPROFILE%/Desktop\"},{\"text\":\"Documents\",\"path\":\"%USERPROFILE%/Documents\"}]"
#define UID_FILE_DIALOG_ENTRIES "[{\"text\":\"scene.ui\",\"kind\":\"file\",\"size\":\"14 KB\",\"modified\":\"Today\",\"selected\":true},{\"text\":\"assets\",\"kind\":\"folder\",\"size\":\"Folder\",\"modified\":\"Yesterday\"},{\"text\":\"preview.png\",\"kind\":\"image\",\"size\":\"240 KB\",\"modified\":\"Monday\"}]"
#define UID_FILE_DIALOG_METRICS(F) \
    F(width,"metrics.dialogWidth","对话框宽度",760,220,8192) \
    F(height,"metrics.dialogHeight","对话框高度",520,160,8192) \
    F(padding,"metrics.padding","内容内边距",12,0,2048) \
    F(sidebar,"metrics.sidebarWidth","常用位置宽度",118,0,4096) \
    F(toolbar,"metrics.toolbarHeight","路径栏高度",30,1,2048) \
    F(footer,"metrics.footerHeight","底部区域高度",74,2,4096) \
    F(row,"metrics.rowHeight","列表行高",24,1,2048) \
    F(buttonWidth,"metrics.buttonWidth","按钮宽度",76,1,4096) \
    F(buttonHeight,"metrics.buttonHeight","按钮高度",26,1,2048) \
    F(buttonGap,"metrics.buttonGap","按钮间距",8,0,2048)
#define UID_FILE_DIALOG_COLORS(F) \
    F(background,"appearance.backgroundColor","窗口背景",0xF7FAFEFFu) \
    F(header,"appearance.headerColor","标题与表头",0xEAF2FBFFu) \
    F(client,"appearance.clientColor","内容背景",0xFFFFFFFFu) \
    F(sidebar,"appearance.sidebarColor","常用位置背景",0xF1F6FCFFu) \
    F(list,"appearance.listColor","文件列表背景",0xFFFFFFFFu) \
    F(input,"appearance.inputColor","输入区域背景",0xFFFFFFFFu) \
    F(button,"appearance.buttonColor","按钮背景",0xF7FBFFFFu) \
    F(buttonHover,"appearance.buttonHoverColor","按钮悬停",0xE8F3FDFFu) \
    F(buttonActive,"appearance.buttonActiveColor","按钮按下",0xD4E7F8FFu) \
    F(buttonFocus,"appearance.buttonFocusColor","按钮焦点",0x2F80D6FFu) \
    F(buttonDisabled,"appearance.buttonDisabledColor","按钮禁用",0xE2EBF3FFu) \
    F(selected,"appearance.selectedColor","选中条目",0xDCEEFFFFu) \
    F(hover,"appearance.hoverColor","悬停条目",0xEEF6FFFFu) \
    F(disabledText,"appearance.disabledTextColor","禁用文字",0x9AA8B8FFu) \
    F(text,"appearance.textColor","主要文字",0x233246FFu) \
    F(muted,"appearance.mutedTextColor","次要文字",0x6B7F95FFu) \
    F(border,"appearance.borderColor","边框",0x9EB6D1FFu)

enum { UID_FILE_FILTERS, UID_FILE_ROOTS, UID_FILE_ENTRIES, UID_FILE_CAPTIONS, UID_FILE_PARTS };
enum { UID_FILE_INITIAL_DIR=UID_FILE_PARTS, UID_FILE_INITIAL_NAME };
enum { UID_FILE_OK, UID_FILE_CANCEL, UID_FILE_UP, UID_FILE_REFRESH, UID_FILE_PATH,
       UID_FILE_NAME, UID_FILE_FOLDER, UID_FILE_TYPE, UID_FILE_CAPTION_COUNT };

typedef struct uid_file_row {
    char *text, *detail, *size, *modified;
    int enabled, selected;
} uid_file_row;

typedef struct uid_file_rows {
    uid_file_row items[UID_FILE_DIALOG_LIMIT];
    int count;
} uid_file_rows;

typedef struct uid_file_data {
    uid_file_rows parts[UID_FILE_PARTS];
} uid_file_data;

typedef struct uid_file_dialog_style {
#define NUMBER(FIELD,KEY,LABEL,DEFAULT,MIN,MAX) float FIELD;
    UID_FILE_DIALOG_METRICS(NUMBER)
#undef NUMBER
    struct {
#define COLOR(FIELD,KEY,LABEL,DEFAULT) uint32_t FIELD;
        UID_FILE_DIALOG_COLORS(COLOR)
#undef COLOR
    } colors;
    const char *title, *directory, *name;
    int mode, showRoots, pathEdit, modal, selectedFilter, hoverEntry;
} uid_file_dialog_style;

extern const char *const uidFileDialogKeys[UID_FILE_PARTS];
extern const char *const uidFileDialogCaptionKeys[UID_FILE_CAPTION_COUNT];
void uidFileRowClear(uid_file_row *row);
void uidFileRowsClear(uid_file_rows *rows);
void uidFileDataClear(uid_file_data *data);
int uidFileRowsRead(uid_file_rows *rows,int part,const char *json);
int uidFileRowsWrite(const uid_file_rows *rows,int part,char **out);
int uidFileDataGet(const uid_document *document,uid_id id,uid_file_data *data);
int uidFileDialogCaptionIndex(const char *key);
const char *uidFileDialogCaption(const uid_file_data *data,int index,int mode);
char *uidFileDialogFilterSpec(const uid_file_rows *rows,int selected);
uid_file_dialog_style uidFileDialogStyle(const uid_document *document,uid_id id);
int uidFileDialogPaint(xui_widget widget,xui_draw_context draw,xui_font font,const uid_file_dialog_style *style,
                       const uid_file_data *data);
int uidFileDialogHit(xui_rect_t bounds,const uid_file_dialog_style *style,const uid_file_data *data,
                     float x,float y,int *part,int *index);
#endif
