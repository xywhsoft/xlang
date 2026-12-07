#ifndef UID_POPUP_MODEL_H
#define UID_POPUP_MODEL_H

#include "uidesign.h"
#include "xui.h"

#define UID_POPUP_LABEL_LIMIT 128
#define UID_POPUP_DEFAULT_COLOR 0x354960FFu
#define UID_POPUP_INITIAL_CONTENT \
    "[{\"text\":\"Project actions\",\"x\":12,\"y\":10,\"width\":220,\"height\":24}," \
    "{\"text\":\"Create new scene\",\"x\":12,\"y\":44,\"width\":220,\"height\":28}," \
    "{\"text\":\"Open recent workspace\",\"x\":12,\"y\":80,\"width\":220,\"height\":28}]"

#define UID_POPUP_FLAGS(F) \
    F(bModal,"behavior.modal","模态弹出",0) \
    F(bConsumeInside,"behavior.consumeInside","拦截内部指针事件",0) \
    F(bMatchOwnerWidth,"behavior.matchOwnerWidth","与触发控件同宽",0)
#define UID_POPUP_CHOICES(F) \
    F(iAnchor,"behavior.anchor","锚点",0,popupAnchors) \
    F(iDirection,"behavior.direction","展开方向",0,popupDirections) \
    F(iOutsidePolicy,"behavior.outsidePolicy","点击外部",0,popupOutside) \
    F(iOwnerPolicy,"behavior.ownerPolicy","点击触发控件",0,popupOwner) \
    F(iEscapePolicy,"behavior.escapePolicy","按 Escape 键",0,popupEscape) \
    F(iFocusPolicy,"behavior.focusPolicy","初始焦点",0,popupFocus) \
    F(iScrollbarMode,"behavior.scrollbarMode","滚动条",1,scrollModeChoices)
#define UID_POPUP_SCROLL(F) \
    F(scrollX,"value.scrollX","水平起始偏移","视口",0,0,262144) \
    F(scrollY,"value.scrollY","垂直起始偏移","视口",0,0,262144)
#define UID_POPUP_METRICS(F) \
    F(fContentWidth,"metrics.contentWidth","内容宽度","尺寸",260,1,8192) \
    F(fContentHeight,"metrics.contentHeight","内容高度","尺寸",180,1,8192) \
    F(fMaxWidth,"metrics.maxWidth","最大宽度","尺寸",0,0,8192) \
    F(fMaxHeight,"metrics.maxHeight","最大高度","尺寸",0,0,8192) \
    F(fGap,"metrics.gap","锚点间距","位置",4,0,4096) \
    F(fOffsetX,"metrics.offsetX","水平偏移","位置",0,-8192,8192) \
    F(fOffsetY,"metrics.offsetY","垂直偏移","位置",0,-8192,8192) \
    F(fMargin,"metrics.margin","距视口边缘","位置",6,0,4096) \
    F(fPadding,"metrics.padding","内容内边距","尺寸",5,0,4096) \
    F(fBorderWidth,"metrics.borderWidth","边框宽度","尺寸",1,0,4096) \
    F(fShadowSize,"metrics.shadowSize","阴影距离","尺寸",4,0,4096) \
    F(fScrollbarSize,"metrics.scrollbarSize","滚动条尺寸","尺寸",8,0,4096)
#define UID_POPUP_PANEL_COLORS(F) \
    F(iPanelColor,"appearance.panelColor","面板","popup.panel.color",0xFAFDFFFFu) \
    F(iBorderColor,"appearance.borderColor","边框","popup.border.color",0x98B4D3FFu) \
    F(iShadowColor,"appearance.shadowColor","阴影","popup.shadow.color",0x233F6028u) \
    F(iBackdropColor,"appearance.backdropColor","背景遮罩","popup.backdrop.color",0x00000000u)
#define UID_POPUP_SCROLL_COLORS(F) \
    F(iTrackColor,"appearance.trackColor","滚动条轨道","popup.scrollbar.track.color",0xE2EEF9FFu) \
    F(iThumbColor,"appearance.thumbColor","滑块","popup.scrollbar.thumb.color",0x5B8BBED2u) \
    F(iHoverColor,"appearance.hoverColor","滑块悬停","popup.scrollbar.hover.color",0x4480C6EBu) \
    F(iActiveColor,"appearance.activeColor","滑块按下","popup.scrollbar.active.color",0x2868AEFFu) \
    F(iFocusColor,"appearance.focusColor","滚动条焦点","popup.scrollbar.focus.color",0x3694E0FFu) \
    F(iDisabledColor,"appearance.disabledColor","禁用滚动条","popup.scrollbar.disabled.color",0xB0BECE96u)

typedef struct uid_popup_label {
    char *text;
    double x, y, width, height;
    uint32_t color;
    int align;
} uid_popup_label;

typedef struct uid_popup_labels {
    int count;
    uid_popup_label items[UID_POPUP_LABEL_LIMIT];
} uid_popup_labels;

void uidPopupLabelsClear(uid_popup_labels *labels);
int uidPopupLabelsRead(const char *json, uid_popup_labels *labels);
int uidPopupLabelsWrite(const uid_popup_labels *labels, char **out);
int uidPopupHasChildren(const uid_document *document, uid_id node);
uint32_t uidPopupLabelFlags(int align);
int uidPopupConfigure(xui_widget popup, const uid_document *document, uid_id node, float zoom, int embedded);
int uidPopupPreviewLayout(xui_widget popup, xui_rect_t origin);
int uidPopupPopulate(xui_widget popup, xui_font font, const uid_popup_labels *labels, float zoom);
int uidPopupLabelAt(xui_widget popup,float x,float y,xui_widget *label); /* World coordinates. */

#endif
