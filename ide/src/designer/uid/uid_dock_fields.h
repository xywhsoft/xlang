#ifndef UID_DOCK_FIELDS_H
#define UID_DOCK_FIELDS_H

#include "uidesign.h"

#define UID_DOCK_METRICS(F) \
    F(fCaptionHeight,"metrics.captionHeight","标题栏高度",24) \
    F(fTabStripHeight,"metrics.tabStripHeight","标签栏高度",25) \
    F(fButtonSize,"metrics.buttonSize","标题按钮大小",16) \
    F(fButtonGap,"metrics.buttonGap","标题按钮间距",4) \
    F(fBorderWidth,"metrics.borderWidth","边框宽度",1) \
    F(fSplitterSize,"metrics.splitterSize","分隔条宽度",5) \
    F(fSplitterHitSize,"metrics.splitterHitSize","分隔条拖动范围",7) \
    F(fMinPaneWidth,"metrics.minPaneWidth","窗格最小宽度",96) \
    F(fMinPaneHeight,"metrics.minPaneHeight","窗格最小高度",72) \
    F(fTabMinWidth,"metrics.tabMinWidth","标签最小宽度",68) \
    F(fTabMaxWidth,"metrics.tabMaxWidth","标签最大宽度",150) \
    F(fTabPaddingX,"metrics.tabPaddingX","标签内边距",12) \
    F(fFloatTitleHeight,"metrics.floatTitleHeight","浮动标题栏高度",27) \
    F(fFloatBorderWidth,"metrics.floatBorderWidth","浮动边框宽度",1) \
    F(fAutoHideStripSize,"metrics.autoHideStripSize","自动隐藏栏宽度",24)

#define UID_DOCK_COLORS(F) \
    F(iBackgroundColor,"appearance.backgroundColor","面板背景","dockpanel.background.color",0xE8F1FAFFu) \
    F(iPaneColor,"appearance.paneColor","窗格背景","dockpanel.pane.color",0xF6FAFEFFu) \
    F(iClientColor,"appearance.clientColor","内容背景","dockpanel.client.color",0xFAFDFFFFu) \
    F(iCaptionColor,"appearance.captionColor","标题栏","dockpanel.caption.color",0xE2EEF9FFu) \
    F(iActiveCaptionColor,"appearance.activeCaptionColor","活动标题栏","dockpanel.caption.active_color",0x2E7DD7FFu) \
    F(iCaptionTextColor,"appearance.captionTextColor","标题文字","dockpanel.caption.text_color",0x2D4158FFu) \
    F(iActiveCaptionTextColor,"appearance.activeCaptionTextColor","活动标题文字","dockpanel.caption.active_text_color",0xFFFFFFFFu) \
    F(iTabColor,"appearance.tabColor","标签背景","dockpanel.tab.color",0xEBF4FCFFu) \
    F(iTabHoverColor,"appearance.tabHoverColor","标签悬停","dockpanel.tab.hover_color",0xDBECFAFFu) \
    F(iActiveTabColor,"appearance.activeTabColor","活动标签","dockpanel.tab.active_color",0xFFFFFFFFu) \
    F(iTabTextColor,"appearance.tabTextColor","标签文字","dockpanel.tab.text_color",0x374C63FFu) \
    F(iActiveTabTextColor,"appearance.activeTabTextColor","活动标签文字","dockpanel.tab.active_text_color",0x23374CFFu) \
    F(iBorderColor,"appearance.borderColor","边框","dockpanel.border.color",0x91B0CFFFu) \
    F(iFocusColor,"appearance.focusColor","焦点边框","dockpanel.focus.color",0x2F7DD6FFu) \
    F(iSplitterColor,"appearance.splitterColor","分隔条","dockpanel.splitter.color",0xD3E2F0FFu) \
    F(iSplitterHoverColor,"appearance.splitterHoverColor","分隔条悬停","dockpanel.splitter.hover_color",0xB1CFEBFFu) \
    F(iSplitterActiveColor,"appearance.splitterActiveColor","分隔条拖动","dockpanel.splitter.active_color",0x388ADCFFu) \
    F(iButtonColor,"appearance.buttonColor","按钮","dockpanel.button.color",0x466380FFu) \
    F(iButtonHoverColor,"appearance.buttonHoverColor","按钮悬停","dockpanel.button.hover_color",0x2976C8FFu) \
    F(iButtonActiveColor,"appearance.buttonActiveColor","按钮按下","dockpanel.button.active_color",0x1458A2FFu) \
    F(iAutoHideColor,"appearance.autoHideColor","自动隐藏标签","dockpanel.auto_hide.color",0xE1EFFAFFu) \
    F(iAutoHideHoverColor,"appearance.autoHideHoverColor","自动隐藏标签悬停","dockpanel.auto_hide.hover_color",0xCAE2F7FFu) \
    F(iFloatTitleColor,"appearance.floatTitleColor","浮动标题栏","dockpanel.float.title_color",0x2F7DD6FFu) \
    F(iFloatBorderColor,"appearance.floatBorderColor","浮动边框","dockpanel.float.border_color",0x2F7DD6FFu)

enum { UID_DOCK_REGION_DEFAULT=-1, UID_DOCK_REGION_PORTION, UID_DOCK_REGION_PIXEL };
typedef struct uid_dock_region {
    int mode;
    double size;
} uid_dock_region;

enum { UID_DOCK_TEXT_COUNT=5 };
typedef struct uid_dock_text {
    char items[UID_DOCK_TEXT_COUNT][UID_MAX_TEXT+1];
} uid_dock_text;

int uidDockRegionsRead(const char *, uid_dock_region [UID_DOCK_REGIONS]);
int uidDockRegionsWrite(const uid_dock_region [UID_DOCK_REGIONS], char **);
int uidDockRegionsGet(const uid_document *, uid_id, uid_dock_region [UID_DOCK_REGIONS]);
uid_dock_region uidDockEffectiveRegion(const uid_document *, uid_id, int region, uid_dock_region);
int uidDockTextRead(const char *, uid_dock_text *);
int uidDockTextWrite(const uid_dock_text *, char **);
int uidDockTextGet(const uid_document *, uid_id, const char *key, uid_dock_text *);
enum { UID_DOCK_METRICS_SET=1, UID_DOCK_COLORS_SET=2 };
unsigned uidDockStyleGroups(const uid_document *, uid_id);
double uidDockTabMaxWidth(const uid_document *,uid_id);

#endif
