#ifndef UID_TOAST_FIELDS_H
#define UID_TOAST_FIELDS_H
#include "uidesign.h"
#include "xui.h"

#define UID_TOAST_TITLE "Build Finished"
#define UID_TOAST_MESSAGE "No errors were reported."
#define UID_TOAST_QUEUE_LIMIT (XUI_TOAST_VISIBLE_CAPACITY+XUI_TOAST_QUEUE_CAPACITY)
#define UID_TOAST_INITIAL_QUEUE \
    "[{\"type\":1,\"title\":\"Build Finished\",\"message\":\"No errors were reported.\",\"duration\":4,\"clickable\":true,\"progress\":0.65}," \
    "{\"type\":2,\"title\":\"Slow Step\",\"message\":\"Asset scan took longer than expected.\",\"duration\":6,\"clickable\":false,\"progress\":0.35}]"
#define UID_TOAST_CHOICES(F) \
    F(type,"behavior.type","通知类型",1,toastTypes) \
    F(placement,"behavior.placement","屏幕位置",0,toastPositions) \
    F(direction,"behavior.direction","堆叠方向",0,toastDirections)
#define UID_TOAST_METRICS(F) \
    F(fWidth,"metrics.width","通知宽度","尺寸",320,32,8192) \
    F(fMinWidth,"metrics.minWidth","最小宽度","尺寸",180,32,8192) \
    F(fMinHeight,"metrics.minHeight","最小高度","尺寸",58,24,8192) \
    F(fMargin,"metrics.margin","视口边距","位置",18,0,4096) \
    F(fGap,"metrics.gap","通知间距","位置",8,0,4096) \
    F(fPaddingX,"metrics.paddingX","水平内边距","尺寸",14,0,4096) \
    F(fPaddingY,"metrics.paddingY","垂直内边距","尺寸",10,0,4096) \
    F(fIconSize,"metrics.iconSize","图标尺寸","尺寸",28,0,4096) \
    F(fIconGap,"metrics.iconGap","图标间距","尺寸",10,0,4096) \
    F(fCloseSize,"metrics.closeSize","关闭按钮尺寸","尺寸",16,0,4096) \
    F(fProgressHeight,"metrics.progressHeight","倒计时条高度","尺寸",2,0,4096)
#define UID_TOAST_COLORS(F) \
    F(iBackgroundColor,"appearance.backgroundColor","背景",0xF7FCFFF6u) \
    F(iBorderColor,"appearance.borderColor","边框",0x80AECFD2u) \
    F(iTextColor,"appearance.textColor","标题",0x1F3A52FFu) \
    F(iMutedTextColor,"appearance.mutedTextColor","正文",0x5C7082FFu) \
    F(iShadowColor,"appearance.shadowColor","阴影",0x06162A30u) \
    F(iInfoColor,"appearance.infoColor","信息",0x4E9FDCFFu) \
    F(iSuccessColor,"appearance.successColor","成功",0x2BB896FFu) \
    F(iWarningColor,"appearance.warningColor","警告",0xE79C2DFFu) \
    F(iErrorColor,"appearance.errorColor","错误",0xD84C5AFFu) \
    F(iCloseColor,"appearance.closeColor","关闭按钮",0x607E94FFu) \
    F(iCloseHoverColor,"appearance.closeHoverColor","关闭按钮悬停",0x1F3A52FFu)

typedef struct uid_toast_row {
    char *title, *message;
    int type, clickable;
    double duration, progress;
} uid_toast_row;

typedef struct uid_toast_queue {
    int count;
    uid_toast_row rows[UID_TOAST_QUEUE_LIMIT];
} uid_toast_queue;

typedef struct uid_toast_style {
    xui_toast_metrics_t metrics;
    xui_toast_colors_t colors;
    const char *title, *message;
    int type, placement, direction;
    double duration;
} uid_toast_style;

void uidToastRowClear(uid_toast_row *row);
void uidToastQueueClear(uid_toast_queue *queue);
int uidToastQueueRead(const char *json, uid_toast_queue *queue);
int uidToastQueueWrite(const uid_toast_queue *queue, char **out);
uid_toast_style uidToastStyle(const uid_document *document, uid_id node, float zoom);
int uidToastCreatePreviewWidget(xui_context context, xui_widget *widget);
uid_toast_row uidToastResolvedRow(const uid_toast_style *style, const uid_toast_queue *queue, int index);
int uidToastPaint(xui_widget widget, xui_draw_context draw, xui_font font, const uid_toast_style *style,
                  const uid_toast_queue *queue, int selected, int hover);
int uidToastHit(xui_rect_t region, const uid_toast_style *style, const uid_toast_queue *queue,
                int selected, float x,float y, int *close);
#endif
