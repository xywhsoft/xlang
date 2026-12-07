#ifndef UID_WINDOW_FIELDS_H
#define UID_WINDOW_FIELDS_H

#define UID_WINDOW_FLAGS(F) \
    F("behavior.topMost","置顶",0,TopMost) \
    F("behavior.showTitleBar","显示标题栏",1,ShowTitleBar) \
    F("behavior.movable","允许拖动",1,Movable) \
    F("behavior.dragAnywhere","从空白内容区拖动",0,DragAnywhere) \
    F("behavior.resizable","允许缩放",1,Resizable) \
    F("behavior.showCollapse","显示折叠按钮",1,ShowCollapse) \
    F("behavior.showMaximize","显示最大化按钮",1,ShowMaximize) \
    F("behavior.showClose","显示关闭按钮",1,ShowClose)

#define UID_WINDOW_CHROME(F) \
    F("metrics.titleBarHeight","标题栏高度","window.titlebar.height",30,20,1024) \
    F("metrics.borderWidth","边框宽度","window.border.width",1,0,128) \
    F("metrics.resizeGrip","缩放热区","window.resize_grip",6,2,128) \
    F("metrics.buttonSize","标题按钮大小","window.button.size",24,12,512)
#define UID_WINDOW_ICON_SIZE(F) F("metrics.iconSize","标题图标大小","window.icon.size",16,1,512)
#define UID_WINDOW_MINIMUM(F) \
    F("metrics.minWidth","最小宽度","window.min_width",120,0,4096) \
    F("metrics.minHeight","最小高度","window.min_height",80,0,4096)
#define UID_WINDOW_ICON_CROP(F) \
    F("icon.x","裁剪 X",fX) \
    F("icon.y","裁剪 Y",fY) \
    F("icon.w","裁剪宽度",fW) \
    F("icon.h","裁剪高度",fH)

#define UID_WINDOW_COLORS(F) \
    F("appearance.backgroundColor","背景","window.background.color",0xF7FAFEFFu) \
    F("appearance.clientColor","内容背景","window.client.color",0xFFFFFFFFu) \
    F("appearance.titleBarColor","活动标题栏","window.titlebar.color",0xDDEBFAFFu) \
    F("appearance.titleTextColor","活动标题文字","window.title.text_color",0x233246FFu) \
    F("appearance.borderColor","边框","window.border.color",0x8EA6C0FFu) \
    F("appearance.buttonColor","标题按钮","window.button.color",0x00000000u) \
    F("appearance.buttonHoverColor","按钮悬停","window.button.hover_color",0xBCD7F5FFu) \
    F("appearance.buttonActiveColor","按钮按下","window.button.active_color",0xA7C9EEFFu)
#define UID_WINDOW_STATE_COLORS(F) \
    F("appearance.inactiveTitleBarColor","非活动标题栏","window.titlebar.inactive_color",0xECF5FBFFu) \
    F("appearance.inactiveTitleTextColor","非活动标题文字","window.title.inactive_text_color",0x667B8EFFu) \
    F("appearance.activeBorderColor","活动边框","window.border.active_color",0x2F80EDFFu) \
    F("appearance.closeHoverColor","关闭按钮悬停","window.close.hover_color",0xFFE2E2FFu) \
    F("appearance.closeActiveColor","关闭按钮按下","window.close.active_color",0xF4CDCDFFu)

static inline double uidWindowMetric(double value, double fallback, double minimum) {
    if (value==0 && minimum>0) return fallback;
    return value<minimum ? minimum : value;
}

#endif
