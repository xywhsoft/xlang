#ifndef UID_SCROLL_CONTROLS_H
#define UID_SCROLL_CONTROLS_H

/* The two XGE containers share settings but expose different child hosts. */
#define UID_SCROLL_VIEWPORT_FIELDS(NUMBER) \
    NUMBER(fContentWidth, "metrics.contentWidth", "内容宽度", "布局", 520, 0, 65536) \
    NUMBER(fContentHeight, "metrics.contentHeight", "内容高度", "布局", 360, 0, 65536) \
    NUMBER(fOffsetX, "value.offsetX", "初始水平偏移", "布局", 0, 0, 65536) \
    NUMBER(fOffsetY, "value.offsetY", "初始垂直偏移", "布局", 0, 0, 65536)

#define UID_SCROLL_CHROME_FIELDS(NUMBER, COLOR, CHOICE, BOOL) \
    CHOICE(iPolicyX, "behavior.policyX", "水平滚动条", 0, scrollPolicyChoices) \
    CHOICE(iPolicyY, "behavior.policyY", "垂直滚动条", 0, scrollPolicyChoices) \
    CHOICE(iScrollbarMode, "behavior.scrollbarMode", "滚动条样式", 0, scrollModeChoices) \
    CHOICE(iWheelAxis, "behavior.wheelAxis", "滚轮方向", 0, wheelAxisChoices) \
    CHOICE(iCornerMode, "behavior.cornerMode", "滚动条交角", 1, cornerModeChoices) \
    BOOL(bContentDragEnabled, "behavior.contentDrag", "允许拖动内容滚动", 0) \
    NUMBER(fScrollbarSize, "metrics.scrollbarSize", "滚动条尺寸", "尺寸", 14, 0, 4096) \
    NUMBER(fMinThumbSize, "metrics.minThumbSize", "滑块最小尺寸", "尺寸", 24, 0, 4096) \
    NUMBER(fButtonSize, "metrics.buttonSize", "按钮尺寸", "尺寸", 16, 0, 4096) \
    NUMBER(fWheelStep, "metrics.wheelStep", "滚轮步长", "尺寸", 48, 1, 4096) \
    UID_SCROLL_COLORS(COLOR)

#define UID_SCROLL_FIELDS(NUMBER, COLOR, CHOICE, BOOL) \
    UID_SCROLL_VIEWPORT_FIELDS(NUMBER) UID_SCROLL_CHROME_FIELDS(NUMBER,COLOR,CHOICE,BOOL)

#define UID_SCROLL_COLORS(COLOR) \
    COLOR(iBackgroundColor, "appearance.backgroundColor", "背景颜色", 0xFFFFFFFFu) \
    COLOR(iTrackColor, "appearance.trackColor", "轨道颜色", 0xE4EBF3FFu) \
    COLOR(iThumbColor, "appearance.thumbColor", "滑块颜色", 0xAAB8C8FFu) \
    COLOR(iHoverColor, "appearance.hoverColor", "悬停颜色", 0x8EA6C0FFu) \
    COLOR(iActiveColor, "appearance.activeColor", "拖动颜色", 0x6F89A6FFu) \
    COLOR(iFocusColor, "appearance.focusColor", "焦点颜色", 0x5B9BE8FFu) \
    COLOR(iDisabledColor, "appearance.disabledColor", "禁用颜色", 0xCED7E2FFu) \
    COLOR(iButtonColor, "appearance.buttonColor", "按钮颜色", 0xEFF5FCFFu) \
    COLOR(iButtonIconColor, "appearance.buttonIconColor", "按钮图标颜色", 0x34475DFFu) \
    COLOR(iCornerColor, "appearance.cornerColor", "交角颜色", 0xEEF3F9FFu) \
    COLOR(iGripColor, "appearance.gripColor", "尺寸手柄颜色", 0x8EA6C0FFu)

#define UID_SCROLL_CONTROLS(CONTROL) \
    CONTROL(ScrollFrame, "xui.scrollFrame", "scroll_frame", scrollFrame, xui_scroll_frame_desc_t, \
            xuiScrollFrameCreate, xuiScrollFrameGetViewportWidget, getViewportWidget) \
    CONTROL(ScrollView, "xui.scrollView", "scroll_view", scrollView, xui_scroll_view_desc_t, \
            xuiScrollViewCreate, xuiScrollViewGetContentWidget, getContentWidget)

#endif
