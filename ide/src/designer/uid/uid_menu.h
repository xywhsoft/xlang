#ifndef UID_MENU_MODEL_H
#define UID_MENU_MODEL_H

#include "uidesign.h"
#include "xui.h"

enum { UID_MENU_NONE, UID_MENU_POPUP, UID_MENU_BAR };
enum { UID_MENU_ITEMS, UID_MENU_MENUS, UID_MENU_SUBMENUS, UID_MENU_PARTS };
enum { UID_MENU_RUNTIME, UID_MENU_PREVIEW_INLINE, UID_MENU_PREVIEW_POPUP };
#define UID_MENU_LIMIT 512
#define UID_MENU_DEPTH (XUI_MENU_ITEM_CAPACITY+XUI_MENUBAR_ITEM_CAPACITY)

#define UID_MENUBAR_METRICS(F) \
    F(fHeight,"metrics.height","菜单栏高度","menubar.height",28,1) \
    F(fPaddingX,"metrics.paddingX","水平内边距","menubar.padding.x",8,0) \
    F(fPaddingY,"metrics.paddingY","垂直内边距","menubar.padding.y",0,0) \
    F(fItemPaddingX,"metrics.itemPaddingX","菜单标题内边距","menubar.item.padding.x",12,0) \
    F(fItemGap,"metrics.itemGap","标题间距","menubar.item.gap",2,0) \
    F(fBorderWidth,"metrics.borderWidth","边框宽度","menubar.border.width",1,0)
#define UID_MENUBAR_COLORS(F) \
    F(iBackgroundColor,"appearance.backgroundColor","背景","menubar.background.color",0xF7FAFEFFu) \
    F(iBorderColor,"appearance.borderColor","边框","menubar.border.color",0x9EB6D1FFu) \
    F(iItemColor,"appearance.itemColor","条目背景","menubar.item.color",0x00000000u) \
    F(iHoverColor,"appearance.hoverColor","悬停背景","menubar.item.hover_color",0xEAF3FFFFu) \
    F(iActiveColor,"appearance.activeColor","展开背景","menubar.item.active_color",0xD9EAFEFFu) \
    F(iTextColor,"appearance.textColor","文字","menubar.text.color",0x233246FFu) \
    F(iDisabledTextColor,"appearance.disabledTextColor","禁用文字","menubar.text.disabled_color",0x8C9AAFFFu) \
    F(iFocusColor,"appearance.focusColor","焦点轮廓","menubar.focus.color",0x5B9BE8FFu)
#define UID_MENU_METRICS(F) \
    F(fItemHeight,"metrics.itemHeight","条目高度","",26,1) \
    F(fSeparatorHeight,"metrics.separatorHeight","分隔线高度","",8,1) \
    F(fPaddingX,"metrics.paddingX","水平内边距","",5,0) \
    F(fPaddingY,"metrics.paddingY","垂直内边距","",4,0) \
    F(fMarkWidth,"metrics.markWidth","勾选标记宽度","",22,0) \
    F(fIconWidth,"metrics.iconWidth","图标宽度","",0,0) \
    F(fShortcutGap,"metrics.shortcutGap","快捷键间距","",24,0) \
    F(fArrowWidth,"metrics.arrowWidth","子菜单箭头宽度","",18,0) \
    F(fMinWidth,"metrics.minWidth","最小宽度","",168,0) \
    F(fMaxHeight,"metrics.maxHeight","最大高度","",0,0)
#define UID_MENU_COLORS(F) \
    F(iPanelColor,"appearance.panelColor","菜单背景","menu.panel.color",0xFAFDFFFFu) \
    F(iBorderColor,"appearance.borderColor","菜单边框","menu.border.color",0x98B4D3FFu) \
    F(iShadowColor,"appearance.shadowColor","阴影","menu.shadow.color",0x233F6028u) \
    F(iHoverColor,"appearance.hoverColor","悬停背景","menu.item.hover_color",0xEAF3FFFFu) \
    F(iTextColor,"appearance.textColor","文字","menu.text.color",0x233246FFu) \
    F(iHoverTextColor,"appearance.hoverTextColor","悬停文字","menu.text.hover_color",0x1F5FA8FFu) \
    F(iDisabledTextColor,"appearance.disabledTextColor","禁用文字","menu.text.disabled_color",0x8C9AAFFFu) \
    F(iShortcutColor,"appearance.shortcutColor","快捷键文字","menu.shortcut.color",0x6D7F95FFu) \
    F(iDangerTextColor,"appearance.dangerTextColor","危险操作文字","menu.text.danger_color",0xD64856FFu) \
    F(iMarkColor,"appearance.markColor","勾选标记","menu.mark.color",0x317ED6FFu) \
    F(iSeparatorColor,"appearance.separatorColor","分隔线","menu.separator.color",0xD0DBE8FFu) \
    F(iFocusColor,"appearance.focusColor","焦点轮廓","menu.focus.color",0x5B9BE8FFu)

#define UID_MENUBAR_INITIAL_ITEMS \
    "[{\"id\":1,\"text\":\"File\",\"mnemonic\":70,\"value\":1},{\"id\":2,\"text\":\"Edit\",\"mnemonic\":69,\"value\":2}," \
    "{\"id\":3,\"text\":\"View\",\"mnemonic\":86,\"value\":3}]"
#define UID_MENUBAR_INITIAL_MENUS \
    "[{\"id\":4,\"parent\":1,\"text\":\"New\",\"default\":true,\"shortcut\":\"Ctrl+N\",\"value\":101}," \
    "{\"id\":5,\"parent\":1,\"text\":\"Open\",\"shortcut\":\"Ctrl+O\",\"value\":102}," \
    "{\"id\":6,\"parent\":1,\"text\":\"Recent\",\"type\":4,\"value\":103},{\"id\":7,\"parent\":1,\"type\":1}," \
    "{\"id\":8,\"parent\":1,\"text\":\"Exit\",\"value\":199},{\"id\":9,\"parent\":2,\"text\":\"Undo\",\"shortcut\":\"Ctrl+Z\",\"value\":201}," \
    "{\"id\":10,\"parent\":2,\"text\":\"Redo\",\"shortcut\":\"Ctrl+Y\",\"value\":202},{\"id\":11,\"parent\":2,\"type\":1}," \
    "{\"id\":12,\"parent\":2,\"text\":\"Find\",\"shortcut\":\"Ctrl+F\",\"value\":203}," \
    "{\"id\":13,\"parent\":3,\"text\":\"Show Grid\",\"type\":2,\"checked\":true,\"value\":301}]"
#define UID_MENUBAR_INITIAL_SUBMENUS \
    "[{\"id\":14,\"parent\":6,\"text\":\"Project Alpha\",\"shortcut\":\"Ctrl+1\",\"value\":1101}," \
    "{\"id\":15,\"parent\":6,\"text\":\"Project Beta\",\"shortcut\":\"Ctrl+2\",\"value\":1102}]"
#define UID_MENU_INITIAL_ITEMS \
    "[{\"id\":1,\"text\":\"New\",\"shortcut\":\"Ctrl+N\",\"value\":1},{\"id\":2,\"text\":\"Open\",\"shortcut\":\"Ctrl+O\",\"value\":2}," \
    "{\"id\":3,\"type\":1},{\"id\":4,\"text\":\"Show Grid\",\"type\":2,\"checked\":true,\"value\":3}," \
    "{\"id\":5,\"text\":\"Danger Action\",\"danger\":true,\"value\":4},{\"id\":6,\"text\":\"More\",\"type\":4,\"value\":5}]"
#define UID_MENU_INITIAL_SUBMENUS \
    "[{\"id\":7,\"parent\":6,\"text\":\"Recent Project\",\"shortcut\":\"Ctrl+R\",\"value\":51}," \
    "{\"id\":8,\"parent\":6,\"text\":\"Settings\",\"value\":52}]"

typedef struct uid_menu_item {
    int id, parent, part, type, mnemonic, value, icon;
    int enabled, checked, preferred, danger;
    char *text, *shortcut;
} uid_menu_item;

typedef struct uid_menu_data {
    int count;
    uid_menu_item items[UID_MENU_LIMIT];
} uid_menu_data;

typedef struct uid_menu_popups {
    int count;
    xui_widget menus[UID_MENU_LIMIT+1];
} uid_menu_popups;

extern const char *const uidMenuKeys[UID_MENU_PARTS];
int uidMenuKind(const char *type);
int uidMenuFind(const uid_menu_data *data, int id);
int uidMenuChildren(const uid_menu_data *data, int parent);
unsigned uidMenuState(const uid_menu_item *item);
void uidMenuItemClear(uid_menu_item *item);
void uidMenuDataClear(uid_menu_data *data);
int uidMenuPartRead(const char *json, int part, uid_menu_data *data);
int uidMenuPartWrite(const uid_menu_data *data, int part, char **out);
int uidMenuDataGet(const uid_document *document, uid_id node, int kind, uid_menu_data *data);
int uidMenuDataSet(uid_document *document, uid_id node, int kind, const uid_menu_data *data);
double uidMenuPopupValue(const uid_document *document, uid_id node, int kind,
                         const char *key, double fallback);

void uidMenuPopupsClear(uid_menu_popups *popups);
int uidMenuPopulate(xui_widget bar, xui_widget owner, xui_font font, const uid_document *document, uid_id node,
                    const uid_menu_data *data, float zoom, int design, uid_menu_popups *popups, xui_widget *root);

#endif
