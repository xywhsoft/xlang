#ifndef UID_MESSAGE_H
#define UID_MESSAGE_H

#include "uidesign.h"
#include "xui.h"

enum { UID_MESSAGE_ROWS, UID_MESSAGE_TEXT, UID_MESSAGE_FILE };
extern const char *const uidMessageKeys[3];

typedef struct uid_message_target {
    int index;
    const char *id;
} uid_message_target;

#define UID_MESSAGE_LIMIT 64
#define UID_MESSAGE_DEFAULT_ROWS \
    "[{\"id\":\"m1\",\"sender\":\"Designer\",\"time\":\"09:20\",\"text\":\"Widget created\",\"type\":1}," \
    "{\"id\":\"m2\",\"sender\":\"You\",\"time\":\"09:21\",\"text\":\"Adjust layout\",\"type\":0}," \
    "{\"id\":\"m3\",\"sender\":\"System\",\"time\":\"09:22\",\"text\":\"Preview updated\",\"type\":2}]"
#define UID_MESSAGE_DEFAULT_TEXT \
    "MESSAGELIST1\nN\t1\t0\tm1\tYou\t09:21\tImported message\nN\t2\t0\tm2\tSystem\t09:22\tImported notice\n"

#define UID_MESSAGE_METRICS(F) \
    F(fPaddingX,"metrics.paddingX","水平内边距",10) \
    F(fPaddingY,"metrics.paddingY","垂直内边距",10) \
    F(fNodeGap,"metrics.nodeGap","消息间距",8) \
    F(fAvatarSize,"metrics.avatarSize","头像尺寸",28) \
    F(fAvatarGap,"metrics.avatarGap","头像间距",8) \
    F(fBubblePaddingX,"metrics.bubblePaddingX","气泡水平内边距",10) \
    F(fBubblePaddingY,"metrics.bubblePaddingY","气泡垂直内边距",7) \
    F(fSystemPaddingX,"metrics.systemPaddingX","系统消息水平内边距",10) \
    F(fSystemPaddingY,"metrics.systemPaddingY","系统消息垂直内边距",5) \
    F(fMetaHeight,"metrics.metaHeight","发送者和时间行高",18) \
    F(fMinBubbleHeight,"metrics.minBubbleHeight","最小气泡高度",28) \
    F(fWheelStep,"metrics.wheelStep","滚轮步长",48)

#define UID_MESSAGE_COLORS(F) \
    F(iBackgroundColor,"appearance.backgroundColor","背景","messagelist.background.color",0xF7FAFEFFu) \
    F(iSelfBubbleColor,"appearance.selfBubbleColor","自己消息背景","messagelist.bubble.self_color",0x317ED6FFu) \
    F(iOtherBubbleColor,"appearance.otherBubbleColor","对方消息背景","messagelist.bubble.other_color",0xFFFFFFFFu) \
    F(iSystemBubbleColor,"appearance.systemBubbleColor","系统消息背景","messagelist.bubble.system_color",0xEAF1F8FFu) \
    F(iSelfTextColor,"appearance.selfTextColor","自己消息文字","messagelist.text.self_color",0xFFFFFFFFu) \
    F(iOtherTextColor,"appearance.otherTextColor","对方消息文字","messagelist.text.other_color",0x233246FFu) \
    F(iSystemTextColor,"appearance.systemTextColor","系统消息文字","messagelist.text.system_color",0x52657AFFu) \
    F(iMetaTextColor,"appearance.metaTextColor","发送者和时间颜色","messagelist.text.meta_color",0x6B7F95FFu) \
    F(iAvatarSelfColor,"appearance.avatarSelfColor","自己头像","messagelist.avatar.self_color",0x317ED6FFu) \
    F(iAvatarOtherColor,"appearance.avatarOtherColor","对方头像","messagelist.avatar.other_color",0x8096B0FFu) \
    F(iHoverColor,"appearance.hoverColor","悬停背景","messagelist.row.hover_color",0xEAF3FFFFu) \
    F(iSelectedColor,"appearance.selectedColor","选中背景","messagelist.row.selected_color",0xD9EAFEFFu) \
    F(iBorderColor,"appearance.borderColor","边框","messagelist.border.color",0xD0DBE8FFu)

typedef struct uid_messages {
    int count;
    xui_message_node_t rows[UID_MESSAGE_LIMIT];
} uid_messages;

void uidMessageRowClear(xui_message_node_t *row);
void uidMessagesClear(uid_messages *rows);
int uidMessageRowSet(xui_message_node_t *row,const char *id,const char *sender,const char *time,const char *text);
int uidMessagesRead(const char *json,uid_messages *rows);
int uidMessagesWrite(const uid_messages *rows,char **out);
int uidMessagesGet(const uid_document *document,uid_id id,uid_messages *rows);
int uidMessageImportFile(xui_widget widget,const char *path);
int uidMessageCreate(xui_context context,xui_font font,xui_widget *out);
int uidMessageStyle(xui_widget widget,const uid_document *document,uid_id id,float zoom);

#endif
