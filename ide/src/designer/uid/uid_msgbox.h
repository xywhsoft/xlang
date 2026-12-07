#ifndef UID_MSGBOX_FIELDS_H
#define UID_MSGBOX_FIELDS_H

#include "uidesign.h"
#include "xui.h"

#define UID_MSGBOX_TITLE "Message"
#define UID_MSGBOX_MESSAGE "Operation completed."
#define UID_MSGBOX_TITLES 4
#define UID_MSGBOX_CUSTOM "[{\"text\":\"Accept\",\"result\":0,\"semantic\":1},{\"text\":\"Cancel\",\"result\":1,\"semantic\":0}]"
#define UID_MSGBOX_METRICS(F) \
    F(fPaddingX,"metrics.paddingX","水平内边距","尺寸",18,0,8192) \
    F(fPaddingY,"metrics.paddingY","垂直内边距","尺寸",16,0,8192) \
    F(fIconSize,"metrics.iconSize","图标尺寸","尺寸",38,0,8192) \
    F(fIconGap,"metrics.iconGap","图标间距","尺寸",14,0,8192) \
    F(fButtonWidth,"metrics.buttonWidth","按钮宽度","尺寸",78,0,8192) \
    F(fButtonHeight,"metrics.buttonHeight","按钮高度","尺寸",28,0,8192) \
    F(fButtonGap,"metrics.buttonGap","按钮间距","尺寸",8,0,8192) \
    F(fFooterHeight,"metrics.footerHeight","底部区域高度","尺寸",50,0,8192) \
    F(fMinMessageHeight,"metrics.minMessageHeight","正文最小高度","尺寸",38,0,8192) \
    F(fMinWidth,"metrics.minWidth","最小宽度","尺寸",320,0,8192) \
    F(fMaxWidth,"metrics.maxWidth","最大宽度","尺寸",680,0,8192)
#define UID_MSGBOX_RATIO(F) F(fMaxWidthRatio,"metrics.maxWidthRatio","视口宽度占比","尺寸",0.8,0.1,1)
#define UID_MSGBOX_COLORS(F) \
    F(iBackdropColor,"appearance.backdropColor","模态遮罩","msgbox.backdrop.color",0x122A425Au) \
    F(iClientColor,"appearance.clientColor","内容背景","window.client.color",0xFAFDFFFFu) \
    F(iMessageColor,"appearance.messageColor","正文","msgbox.text.color",0x22344EFFu) \
    F(iMutedTextColor,"appearance.mutedTextColor","弱化文字","msgbox.text.muted_color",0x5D718AFFu) \
    F(iIconColor,"appearance.iconColor","内置图标","msgbox.icon.color",0x2384D6FFu) \
    F(iButtonColor,"appearance.buttonColor","按钮背景","",0xF7FBFFFFu) \
    F(iButtonHoverColor,"appearance.buttonHoverColor","按钮悬停","",0xE8F3FDFFu) \
    F(iButtonActiveColor,"appearance.buttonActiveColor","按钮按下","",0xD4E7F8FFu) \
    F(iButtonFocusColor,"appearance.buttonFocusColor","按钮焦点","",0x2F80D6FFu) \
    F(iButtonDisabledColor,"appearance.buttonDisabledColor","按钮禁用","",0xE2EBF3FFu)
#define UID_MSGBOX_BORDER(F) F(iBorderColor,"appearance.borderColor","边框","window.border.color",0x9EB6D1FFu)

typedef struct uid_msgbox_row {
    char *text;
    int result, semantic;
} uid_msgbox_row;

typedef struct uid_msgbox_buttons {
    char *titles[UID_MSGBOX_TITLES];
    uid_msgbox_row rows[XUI_MSGBOX_BUTTON_CAPACITY];
    int count;
} uid_msgbox_buttons;

enum { UID_MSGBOX_HIT_NONE=-1, UID_MSGBOX_HIT_MESSAGE=-2, UID_MSGBOX_HIT_ICON=-3 };

extern const char *const uidMsgBoxKeys[2];
extern const char *const uidMsgBoxDefaultTitles[UID_MSGBOX_TITLES];

void uidMsgBoxButtonsClear(uid_msgbox_buttons *buttons);
int uidMsgBoxPartRead(uid_msgbox_buttons *buttons,int custom,const char *json);
int uidMsgBoxPartWrite(const uid_msgbox_buttons *buttons,int custom,char **out);
int uidMsgBoxButtonsGet(const uid_document *document,uid_id id,uid_msgbox_buttons *buttons);
int uidMsgBoxEffectiveRows(const uid_msgbox_buttons *buttons,xui_msgbox_button_t rows[XUI_MSGBOX_BUTTON_CAPACITY]);
int uidMsgBoxApplyButtons(xui_msgbox box,int mode,const uid_msgbox_buttons *buttons);
int uidMsgBoxHit(xui_msgbox box,float x,float y); /* World coordinates, native button index or UID_MSGBOX_HIT_*. */
int uidMsgBoxButtonRow(int mode,int button);
int uidMsgBoxCreate(const uid_document *document,uid_id id,xui_context xui,xui_font font,float zoom,xui_msgbox *out);
int uidMsgBoxSetIcon(xui_msgbox box,const uid_document *document,uid_id id,xui_surface icon);
int uidMsgBoxPreviewButtons(xui_msgbox box);
int uidMsgBoxEmbed(xui_msgbox box,xui_widget host);
#endif
